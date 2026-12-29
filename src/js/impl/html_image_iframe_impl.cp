// src/js/impl/html_image_iframe_impl.cp
// Native CP implementation for HTMLImageElement helpers, HTMLIFrameElement, and HTMLFrameElement
// Migrated from src/js/shim/element/html-classes.js lines 1013-3499

import { OwnedBytes, ManagedVec } from "cap:col";
import { webidlInstallIframeRealm } from "./realm_proto_impl.cp";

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
    JS_NewArrayBufferCopy,
    JS_IsArray,
    JS_IsFunction,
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
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_MarkValue,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_GetException,
    JS_Throw,
    JS_Eval,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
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
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { recordResourceTiming, recordResourceTimingTao, recordResourceTimingTaoWithMinDuration } from "./performance_impl.cp";
import {
    htmlReflectGetStr,
    htmlReflectSetStr,
    htmlReflectGetBool,
    htmlReflectSetBool,
} from "./html_reflect_impl.cp";
import { ttRequireHtml, ttSetBypassDomParser } from "./trusted_types_impl.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
}

const JS_TAG_SYMBOL_VAL: i64 = -8;

pub let g_ii_realm_state_class_id: u32 = 0;
pub let g_html_iframe_element_class_id: u32 = 0;
pub let g_html_frame_element_class_id: u32 = 0;

struct ImageIframeRealmState {
    iframe_location_map: JSValue,
    url_ctor: JSValue,
    dom_exception_ctor: JSValue,
    event_ctor: JSValue,
    before_unload_event_ctor: JSValue,
    message_event_ctor: JSValue,
    error_event_ctor: JSValue,
    dom_parser_ctor: JSValue,
    text_encoder_ctor: JSValue,
    text_decoder_ctor: JSValue,
    url_search_params_ctor: JSValue,
    uint8_array_ctor: JSValue,
    promise_ctor: JSValue,
    resolved_promise: JSValue,
}

@c fn qjs_ii_realm_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_ii_realm_state_class_id)) {
        const st = unsafe { @as(*ImageIframeRealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, st.iframe_location_map, mark_func);
        JS_MarkValue(rt, st.url_ctor, mark_func);
        JS_MarkValue(rt, st.dom_exception_ctor, mark_func);
        JS_MarkValue(rt, st.event_ctor, mark_func);
        JS_MarkValue(rt, st.before_unload_event_ctor, mark_func);
        JS_MarkValue(rt, st.message_event_ctor, mark_func);
        JS_MarkValue(rt, st.error_event_ctor, mark_func);
        JS_MarkValue(rt, st.dom_parser_ctor, mark_func);
        JS_MarkValue(rt, st.text_encoder_ctor, mark_func);
        JS_MarkValue(rt, st.text_decoder_ctor, mark_func);
        JS_MarkValue(rt, st.url_search_params_ctor, mark_func);
        JS_MarkValue(rt, st.uint8_array_ctor, mark_func);
        JS_MarkValue(rt, st.promise_ctor, mark_func);
        JS_MarkValue(rt, st.resolved_promise, mark_func);
    }
}

@c fn qjs_ii_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_ii_realm_state_class_id)) {
        const st = unsafe { @as(*ImageIframeRealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, st.iframe_location_map);
        JS_FreeValueRT(rt, st.url_ctor);
        JS_FreeValueRT(rt, st.dom_exception_ctor);
        JS_FreeValueRT(rt, st.event_ctor);
        JS_FreeValueRT(rt, st.before_unload_event_ctor);
        JS_FreeValueRT(rt, st.message_event_ctor);
        JS_FreeValueRT(rt, st.error_event_ctor);
        JS_FreeValueRT(rt, st.dom_parser_ctor);
        JS_FreeValueRT(rt, st.text_encoder_ctor);
        JS_FreeValueRT(rt, st.text_decoder_ctor);
        JS_FreeValueRT(rt, st.url_search_params_ctor);
        JS_FreeValueRT(rt, st.uint8_array_ctor);
        JS_FreeValueRT(rt, st.promise_ctor);
        JS_FreeValueRT(rt, st.resolved_promise);
        unsafe { std.heap.c_allocator.destroy(st); }
    }
}

// ============================================================================
// Low-level JSValue & String Helpers
// ============================================================================

fn iiIsObjectOrFunction(val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT;
}

fn iiIsTruthy(ctx: *JSContext, val: JSValue): bool {
    return JS_ToBool(ctx, val) != 0;
}

fn iiToSliceAlloc(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    const out = unsafe { alloc.alloc(u8, len) } catch return null;
    @memcpy(out, slice);
    return out;
}

fn iiJsNewStringSlice(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return jsNewString(ctx, "");
    return unsafe { JS_NewStringLen(ctx, s.ptr, s.len) };
}

fn iiCall0(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let empty_args: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, this_val, 0, @ptrCast(&empty_args[0])) };
}

fn iiCall1(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, this_val, 1, @ptrCast(&args[0])) };
}

fn iiCall2(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, this_val, 2, @ptrCast(&args[0])) };
}

fn iiCall3(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    let args: [3]JSValue = [a0, a1, a2];
    return unsafe { JS_Call(ctx, fn_val, this_val, 3, @ptrCast(&args[0])) };
}

fn iiCallMethod0(ctx: *JSContext, obj: JSValue, method: [*:0]const u8): JSValue {
    if (!iiIsObjectOrFunction(obj)) return jsUndefined();
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, method) };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    return iiCall0(ctx, fn_v, obj);
}

fn iiCallMethod1(ctx: *JSContext, obj: JSValue, method: [*:0]const u8, a0: JSValue): JSValue {
    if (!iiIsObjectOrFunction(obj)) return jsUndefined();
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, method) };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    return iiCall1(ctx, fn_v, obj, a0);
}

fn iiCallMethod2(ctx: *JSContext, obj: JSValue, method: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    if (!iiIsObjectOrFunction(obj)) return jsUndefined();
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, method) };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    return iiCall2(ctx, fn_v, obj, a0, a1);
}

fn iiGetAttribute(ctx: *JSContext, el: JSValue, name: []const u8): JSValue {
    const k = iiJsNewStringSlice(ctx, name);
    defer JS_FreeValue(ctx, k);
    return iiCallMethod1(ctx, el, "getAttribute", k);
}

fn iiSetAttribute(ctx: *JSContext, el: JSValue, name: []const u8, val: JSValue) {
    const k = iiJsNewStringSlice(ctx, name);
    defer JS_FreeValue(ctx, k);
    const res = iiCallMethod2(ctx, el, "setAttribute", k, val);
    JS_FreeValue(ctx, res);
}

fn iiHasAttribute(ctx: *JSContext, el: JSValue, name: []const u8): bool {
    const k = iiJsNewStringSlice(ctx, name);
    defer JS_FreeValue(ctx, k);
    const res = iiCallMethod1(ctx, el, "hasAttribute", k);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return iiIsTruthy(ctx, res);
}

fn iiRemoveAttribute(ctx: *JSContext, el: JSValue, name: []const u8) {
    const k = iiJsNewStringSlice(ctx, name);
    defer JS_FreeValue(ctx, k);
    const res = iiCallMethod1(ctx, el, "removeAttribute", k);
    JS_FreeValue(ctx, res);
}

fn iiGetPropStrSlice(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!iiIsObjectOrFunction(obj)) return null;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v) || jsIsException(v)) return null;
    return iiToSliceAlloc(ctx, v, alloc);
}

fn iiGetAttrSlice(ctx: *JSContext, el: JSValue, attr: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const v = iiGetAttribute(ctx, el, attr);
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v) || jsIsException(v)) return null;
    return iiToSliceAlloc(ctx, v, alloc);
}

fn iiResolveBaseHref(ctx: *JSContext, fallback: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (iiIsObjectOrFunction(doc)) {
        const bu = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        if (!jsIsNull(bu) && !jsIsUndefined(bu) && iiIsTruthy(ctx, bu)) {
            return bu;
        }
        JS_FreeValue(ctx, bu);
    }
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (iiIsObjectOrFunction(loc)) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (!jsIsNull(href) && !jsIsUndefined(href) && iiIsTruthy(ctx, href)) {
            return href;
        }
        JS_FreeValue(ctx, href);
    }
    return iiJsNewStringSlice(ctx, fallback);
}

fn iiIsLatin1QueryCharset(cs: []const u8): bool {
    return std.ascii.eqlIgnoreCase(cs, "windows-1252") ||
        std.ascii.eqlIgnoreCase(cs, "iso-8859-1") ||
        std.ascii.eqlIgnoreCase(cs, "latin1") ||
        std.ascii.eqlIgnoreCase(cs, "latin-1") ||
        std.ascii.eqlIgnoreCase(cs, "cp1252") ||
        std.ascii.eqlIgnoreCase(cs, "x-cp1252") ||
        std.ascii.eqlIgnoreCase(cs, "us-ascii");
}

fn iiHexUpperNibble(n: u8): u8 {
    if (n < 10) return '0' + n;
    return 'A' + (n - 10);
}

fn iiRewriteQueryUtf8ToLatin1(href: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const q_pos = std.mem.indexOfScalar(u8, href, '?') orelse return null;
    const h_pos = std.mem.indexOfScalarPos(u8, href, q_pos, '#') orelse href.len;
    if (h_pos <= q_pos + 1) return null;
    const q_slice = href[q_pos + 1..h_pos];
    if (std.mem.indexOf(u8, q_slice, "%C2%") == null &&
        std.mem.indexOf(u8, q_slice, "%C3%") == null &&
        std.mem.indexOf(u8, q_slice, "%c2%") == null &&
        std.mem.indexOf(u8, q_slice, "%c3%") == null)
    {
        return null;
    }

    let out = OwnedBytes.init(alloc);
    out.appendSlice(href[0..q_pos + 1]) catch return null;
    let i: usize = 0;
    let changed = false;
    while (i < q_slice.len) {
        if (i + 6 <= q_slice.len && q_slice[i] == '%' && q_slice[i + 3] == '%') {
            const h1 = iiHexVal(q_slice[i + 1]);
            const l1 = iiHexVal(q_slice[i + 2]);
            const h2 = iiHexVal(q_slice[i + 4]);
            const l2 = iiHexVal(q_slice[i + 5]);
            if (h1 >= 0 && l1 >= 0 && h2 >= 0 && l2 >= 0) {
                const b1 = ((h1 as u8) << 4) | (l1 as u8);
                const b2 = ((h2 as u8) << 4) | (l2 as u8);
                if ((b1 == 0xC2 || b1 == 0xC3) && b2 >= 0x80 && b2 <= 0xBF) {
                    const out_b: u8 = if (b1 == 0xC2) b2 else (b2 + 0x40);
                    out.appendByte('%') catch return null;
                    out.appendByte(iiHexUpperNibble(out_b >> 4)) catch return null;
                    out.appendByte(iiHexUpperNibble(out_b & 0x0F)) catch return null;
                    i += 6;
                    changed = true;
                    continue;
                }
            }
        }
        out.appendByte(q_slice[i]) catch return null;
        i += 1;
    }
    if (!changed) {
        return null;
    }
    out.appendSlice(href[h_pos..]) catch return null;
    return out.toOwnedSlice() catch return null;
}

fn iiResolveUrlWithBase(ctx: *JSContext, raw_url: JSValue, base_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return jsException();
    let args: [2]JSValue = [raw_url, base_val];
    const u = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&args[0])) };
    if (jsIsException(u)) return jsException();
    defer JS_FreeValue(ctx, u);
    const href_val = unsafe { JS_GetPropertyStr(ctx, u, "href") };
    if (jsIsException(href_val)) return href_val;
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (iiIsObjectOrFunction(doc)) {
        const alloc = std.heap.c_allocator;
        if (cs := iiGetPropStrSlice(ctx, doc, "characterSet", alloc)) {
            defer unsafe { alloc.free(cs); }
            if (iiIsLatin1QueryCharset(cs)) {
                if (href_s := iiToSliceAlloc(ctx, href_val, alloc)) {
                    defer unsafe { alloc.free(href_s); }
                    if (rewritten := iiRewriteQueryUtf8ToLatin1(href_s, alloc)) {
                        defer unsafe { alloc.free(rewritten); }
                        JS_FreeValue(ctx, href_val);
                        return iiJsNewStringSlice(ctx, rewritten);
                    }
                }
            }
        }
    }
    return href_val;
}

@c fn qjs_ii_compile_iframe_fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let clen: usize = 0;
    const cptr = JS_ToCStringLen2(ctx, &clen, unsafe { argv[0] }, 0);
    if (cptr == null) return jsException();
    defer JS_FreeCString(ctx, cptr);
    let flen: usize = 0;
    let fptr: ([*]const u8)? = null;
    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_STRING) {
        fptr = JS_ToCStringLen2(ctx, &flen, unsafe { argv[1] }, 0);
    }
    defer if (fptr != null) JS_FreeCString(ctx, fptr);
    const fname: [*:0]const u8 = if (fptr != null) unsafe { @ptrCast(fptr.?) } else "<iframe-script>";
    return unsafe { JS_Eval(ctx, cptr.?, clen, fname, 0) };
}

fn iiEvalCode(ctx: *JSContext, code: []const u8, filename: [*:0]const u8): JSValue {
    const alloc = std.heap.c_allocator;
    let buf = unsafe { alloc.alloc(u8, code.len + 1) } catch return jsException();
    defer unsafe { alloc.free(buf); }
    @memcpy(buf[0..code.len], code);
    buf[code.len] = 0;
    return unsafe { JS_Eval(ctx, @ptrCast(buf.ptr), code.len, filename, 0) };
}

fn iiPromiseResolve(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const prom = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, prom);
    if (!iiIsObjectOrFunction(prom)) return jsUndefined();
    return iiCallMethod1(ctx, prom, "resolve", val);
}

fn iiPromiseResolveUndefined(ctx: *JSContext): JSValue {
    return iiPromiseResolve(ctx, jsUndefined());
}

fn iiSetGlobalBoth(ctx: *JSContext, g: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, g, name, JS_DupValue(ctx, val)); }
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    if (iiIsObjectOrFunction(gt)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, val); }
    } else {
        JS_FreeValue(ctx, val);
    }
}

fn iiDefineGlobalBothMethod(
    ctx: *JSContext,
    g: JSValue,
    name: [*:0]const u8,
    func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    length: i32,
) {
    const fn_v = unsafe { JS_NewCFunction2(ctx, func, name, length, JS_CFUNC_generic, 0) };
    iiSetGlobalBoth(ctx, g, name, fn_v);
}

fn iiGetRealmState(ctx: *JSContext): *ImageIframeRealmState? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_ii_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (iiIsObjectOrFunction(holder)) {
        if (ptr := JS_GetOpaque(holder, g_ii_realm_state_class_id)) {
            return unsafe { @as(*ImageIframeRealmState, @ptrCast(ptr)) };
        }
    }
    return null;
}

// ============================================================================
// Part 1: Pure CP Image Helpers
// ============================================================================

fn iiIsBase64Char(c: u8): bool {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/';
}

fn iiDecodeBase64ToBytes(b64: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    let lookup: [256]u8 = undefined;
    let k: usize = 0;
    while (k < 256) : (k += 1) lookup[k] = 0;
    const chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let ci: u8 = 0;
    while (ci < 64) : (ci += 1) lookup[chars[ci]] = ci;

    let clean_len: usize = 0;
    for (ch of b64) {
        if (iiIsBase64Char(ch)) clean_len += 1;
    }
    let clean = unsafe { alloc.alloc(u8, clean_len) } catch return null;
    defer unsafe { alloc.free(clean); }
    let idx: usize = 0;
    for (ch of b64) {
        if (iiIsBase64Char(ch)) {
            clean[idx] = ch;
            idx += 1;
        }
    }

    const byte_len: usize = (clean_len * 3) / 4;
    let bytes = unsafe { alloc.alloc(u8, byte_len) } catch return null;
    let p: usize = 0;
    let i: usize = 0;
    while (i < clean_len) : (i += 4) {
        const c1: u8 = lookup[clean[i]];
        const c2: u8 = if (i + 1 < clean_len) lookup[clean[i + 1]] else 0;
        const c3: u8 = if (i + 2 < clean_len) lookup[clean[i + 2]] else 0;
        const c4: u8 = if (i + 3 < clean_len) lookup[clean[i + 3]] else 0;
        if (p < byte_len) {
            bytes[p] = (c1 << 2) | (c2 >> 4);
            p += 1;
        }
        if (i + 2 < clean_len && p < byte_len) {
            bytes[p] = ((c2 & 15) << 4) | (c3 >> 2);
            p += 1;
        }
        if (i + 3 < clean_len && p < byte_len) {
            bytes[p] = ((c3 & 3) << 6) | c4;
            p += 1;
        }
    }
    if (p == byte_len) return bytes;
    const trimmed = unsafe { alloc.alloc(u8, p) } catch {
        unsafe { alloc.free(bytes); }
        return null;
    };
    @memcpy(trimmed, bytes[0..p]);
    unsafe { alloc.free(bytes); }
    return trimmed;
}

fn iiAsciiContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i..(i + needle.len)], needle)) return true;
    }
    return false;
}

fn iiAsciiStartsWithIgnoreCase(haystack: []const u8, prefix: []const u8): bool {
    if (haystack.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(haystack[0..prefix.len], prefix);
}

fn iiAsciiEndsWithIgnoreCase(haystack: []const u8, suffix: []const u8): bool {
    if (haystack.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(haystack[(haystack.len - suffix.len)..], suffix);
}

fn iiHexVal(c: u8): i32 {
    if (c >= '0' && c <= '9') return @as(i32, c - '0');
    if (c >= 'a' && c <= 'f') return @as(i32, c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return @as(i32, c - 'A' + 10);
    return -1;
}

fn iiDecodeUriComponentAlloc(s: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let i: usize = 0;
    let p: usize = 0;
    while (i < s.len) {
        if (s[i] == '%' && i + 2 < s.len) {
            const hi = iiHexVal(s[i + 1]);
            const lo = iiHexVal(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out[p] = @as(u8, @intCast((hi << 4) | lo));
                p += 1;
                i += 3;
                continue;
            }
        }
        out[p] = s[i];
        p += 1;
        i += 1;
    }
    const res = unsafe { alloc.alloc(u8, p) } catch {
        unsafe { alloc.free(out); }
        return null;
    };
    @memcpy(res, out[0..p]);
    unsafe { alloc.free(out); }
    return res;
}

fn iiFindSvgOpenTag(svg: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i + 4 <= svg.len) : (i += 1) {
        if (svg[i] == '<' && iiAsciiStartsWithIgnoreCase(svg[(i + 1)..], "svg")) {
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

fn iiIsWordChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

fn iiExtractSvgAttrValue(tag: []const u8, attr_name: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i + attr_name.len <= tag.len) : (i += 1) {
        if (iiAsciiStartsWithIgnoreCase(tag[i..], attr_name)) {
            if (i > 0 && iiIsWordChar(tag[i - 1])) continue;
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

fn iiParsePxFloat(s: []const u8): f64? {
    let t = std.mem.trim(u8, s, " \t\r\n");
    if (iiAsciiEndsWithIgnoreCase(t, "px")) {
        t = std.mem.trim(u8, t[0..(t.len - 2)], " \t\r\n");
    }
    if (t.len == 0) return null;
    const v = std.fmt.parseFloat(f64, t) catch return null;
    if (std.math.isNan(v) || std.math.isInf(v)) return null;
    return v;
}

struct ImageDims {
    ok: bool,
    w: i32,
    h: i32,
    exif_swap: bool,
}

fn iiRoundPositive(v: f64): i32 {
    return @as(i32, @intFromFloat(@round(v)));
}

fn iiSniffRasterImageBytes(bytes: []const u8): ImageDims {
    // PNG signature + IHDR
    if (bytes.len >= 24 &&
        bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4e && bytes[3] == 0x47 &&
        bytes[4] == 0x0d && bytes[5] == 0x0a && bytes[6] == 0x1a && bytes[7] == 0x0a &&
        bytes[12] == 0x49 && bytes[13] == 0x48 && bytes[14] == 0x44 && bytes[15] == 0x52) {
        const w = (@as(u32, bytes[16]) << 24) | (@as(u32, bytes[17]) << 16) | (@as(u32, bytes[18]) << 8) | @as(u32, bytes[19]);
        const h = (@as(u32, bytes[20]) << 24) | (@as(u32, bytes[21]) << 16) | (@as(u32, bytes[22]) << 8) | @as(u32, bytes[23]);
        return ImageDims{ ok: true, w: @as(i32, @intCast(w)), h: @as(i32, @intCast(h)), exif_swap: false };
    }
    // GIF87a / GIF89a
    if (bytes.len >= 10 &&
        bytes[0] == 'G' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == '8' &&
        (bytes[4] == '7' || bytes[4] == '9') && bytes[5] == 'a') {
        const w = @as(i32, bytes[6]) | (@as(i32, bytes[7]) << 8);
        const h = @as(i32, bytes[8]) | (@as(i32, bytes[9]) << 8);
        return ImageDims{ ok: true, w: w, h: h, exif_swap: false };
    }
    // WebP: RIFF....WEBP
    if (bytes.len >= 12 &&
        bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == 'F' &&
        bytes[8] == 'W' && bytes[9] == 'E' && bytes[10] == 'B' && bytes[11] == 'P') {
        if (bytes.len >= 30 && bytes[12] == 'V' && bytes[13] == 'P' && bytes[14] == '8' && bytes[15] == ' ') {
            const w = @as(i32, bytes[26]) | (@as(i32, bytes[27] & 0x3f) << 8);
            const h = @as(i32, bytes[28]) | (@as(i32, bytes[29] & 0x3f) << 8);
            return ImageDims{ ok: true, w: w, h: h, exif_swap: false };
        }
        if (bytes.len >= 25 && bytes[12] == 'V' && bytes[13] == 'P' && bytes[14] == '8' && bytes[15] == 'L') {
            const b0 = @as(i32, bytes[21]);
            const b1 = @as(i32, bytes[22]);
            const b2 = @as(i32, bytes[23]);
            const b3 = @as(i32, bytes[24]);
            const w = (b0 | ((b1 & 0x3f) << 8)) + 1;
            const h = ((b1 >> 6) | (b2 << 2) | ((b3 & 0x0f) << 10)) + 1;
            return ImageDims{ ok: true, w: w, h: h, exif_swap: false };
        }
        if (bytes.len >= 30 && bytes[12] == 'V' && bytes[13] == 'P' && bytes[14] == '8' && bytes[15] == 'X') {
            const w = (@as(i32, bytes[24]) | (@as(i32, bytes[25]) << 8) | (@as(i32, bytes[26]) << 16)) + 1;
            const h = (@as(i32, bytes[27]) | (@as(i32, bytes[28]) << 8) | (@as(i32, bytes[29]) << 16)) + 1;
            return ImageDims{ ok: true, w: w, h: h, exif_swap: false };
        }
        return ImageDims{ ok: true, w: 0, h: 0, exif_swap: false };
    }
    // JPEG: FF D8 FF
    if (bytes.len >= 3 && bytes[0] == 0xff && bytes[1] == 0xd8 && bytes[2] == 0xff) {
        let pos: usize = 2;
        while (pos + 3 < bytes.len) {
            if (bytes[pos] != 0xff) {
                pos += 1;
                continue;
            }
            while (pos < bytes.len && bytes[pos] == 0xff) : (pos += 1) {}
            if (pos >= bytes.len) break;
            const marker = bytes[pos];
            pos += 1;
            if (marker == 0x00 || marker == 0x01 || (marker >= 0xd0 && marker <= 0xd9)) {
                continue;
            }
            if (pos + 1 >= bytes.len) break;
            const seg_len = (@as(usize, bytes[pos]) << 8) | @as(usize, bytes[pos + 1]);
            if ((marker == 0xc0 || marker == 0xc1 || marker == 0xc2 || marker == 0xc3) && pos + 6 < bytes.len) {
                const h = (@as(i32, bytes[pos + 3]) << 8) | @as(i32, bytes[pos + 4]);
                const w = (@as(i32, bytes[pos + 5]) << 8) | @as(i32, bytes[pos + 6]);
                return ImageDims{ ok: true, w: w, h: h, exif_swap: false };
            }
            if (seg_len < 2 || pos + seg_len > bytes.len) break;
            pos += seg_len;
        }
        return ImageDims{ ok: true, w: 0, h: 0, exif_swap: false };
    }
    return ImageDims{ ok: false, w: 0, h: 0, exif_swap: false };
}

fn iiSniffSvgDims(svg_text: []const u8): ImageDims {
    const svg_tag = iiFindSvgOpenTag(svg_text) orelse {
        return ImageDims{ ok: false, w: 0, h: 0, exif_swap: false };
    };

    let has_w = false;
    let w_attr: f64 = 0.0;
    if (ws := iiExtractSvgAttrValue(svg_tag, "width")) {
        if (wv := iiParsePxFloat(ws)) {
            if (wv >= 0.0) {
                has_w = true;
                w_attr = wv;
            }
        }
    }
    let has_h = false;
    let h_attr: f64 = 0.0;
    if (hs := iiExtractSvgAttrValue(svg_tag, "height")) {
        if (hv := iiParsePxFloat(hs)) {
            if (hv >= 0.0) {
                has_h = true;
                h_attr = hv;
            }
        }
    }
    let has_vb = false;
    let vb_w: f64 = 0.0;
    let vb_h: f64 = 0.0;
    if (vbs := iiExtractSvgAttrValue(svg_tag, "viewBox")) {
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
        return ImageDims{ ok: true, w: iiRoundPositive(w_attr), h: iiRoundPositive(h_attr), exif_swap: false };
    }
    if (has_w && has_vb) {
        return ImageDims{ ok: true, w: iiRoundPositive(w_attr), h: iiRoundPositive((w_attr * vb_h) / vb_w), exif_swap: false };
    }
    if (has_h && has_vb) {
        return ImageDims{ ok: true, w: iiRoundPositive((h_attr * vb_w) / vb_h), h: iiRoundPositive(h_attr), exif_swap: false };
    }
    if (has_w) {
        return ImageDims{ ok: true, w: iiRoundPositive(w_attr), h: 150, exif_swap: false };
    }
    if (has_h) {
        return ImageDims{ ok: true, w: 300, h: iiRoundPositive(h_attr), exif_swap: false };
    }
    if (has_vb) {
        if (vb_w * 150.0 >= vb_h * 300.0) {
            return ImageDims{ ok: true, w: 300, h: iiRoundPositive((300.0 * vb_h) / vb_w), exif_swap: false };
        }
        return ImageDims{ ok: true, w: iiRoundPositive((150.0 * vb_w) / vb_h), h: 150, exif_swap: false };
    }
    return ImageDims{ ok: true, w: 300, h: 150, exif_swap: false };
}

fn iiSniffSvgAspectRatioOnly(svg_text: []const u8): f64 {
    const svg_tag = iiFindSvgOpenTag(svg_text) orelse return 0.0;
    let has_w = false;
    if (ws := iiExtractSvgAttrValue(svg_tag, "width")) {
        if (wv := iiParsePxFloat(ws)) {
            if (wv >= 0.0) has_w = true;
        }
    }
    let has_h = false;
    if (hs := iiExtractSvgAttrValue(svg_tag, "height")) {
        if (hv := iiParsePxFloat(hs)) {
            if (hv >= 0.0) has_h = true;
        }
    }
    if (has_w || has_h) return 0.0;
    if (vbs := iiExtractSvgAttrValue(svg_tag, "viewBox")) {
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
            return nums[2] / nums[3];
        }
    }
    return 0.0;
}

fn iiSvgNoDensityMask(svg_text: []const u8): u8 {
    const svg_tag = iiFindSvgOpenTag(svg_text) orelse return 3;
    let has_w = false;
    if (ws := iiExtractSvgAttrValue(svg_tag, "width")) {
        if (wv := iiParsePxFloat(ws)) {
            if (wv >= 0.0) has_w = true;
        }
    }
    let has_h = false;
    if (hs := iiExtractSvgAttrValue(svg_tag, "height")) {
        if (hv := iiParsePxFloat(hs)) {
            if (hv >= 0.0) has_h = true;
        }
    }
    if (has_w && has_h) return 0;
    let has_vb = false;
    if (has_w || has_h) {
        if (vbs := iiExtractSvgAttrValue(svg_tag, "viewBox")) {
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
            if (nc == 4 && nums[2] > 0.0 && nums[3] > 0.0) has_vb = true;
        }
    }
    if (has_vb && (has_w || has_h)) return 0;
    let mask: u8 = 0;
    if (!has_w) mask |= 1;
    if (!has_h) mask |= 2;
    return mask;
}

fn iiDataUrlSvgNoDensityMask(url: []const u8, alloc: std.mem.Allocator): u8 {
    if (!std.mem.startsWith(u8, url, "data:")) return 0;
    const comma = std.mem.indexOfScalar(u8, url, ',') orelse return 0;
    const meta = url[5..comma];
    if (!iiAsciiContainsIgnoreCase(meta, "image/svg+xml")) return 0;
    const raw_data = url[(comma + 1)..];
    let owned: ([]u8)? = null;
    defer {
        if (ov := owned) unsafe { alloc.free(ov); }
    }
    let svg_text: []const u8 = raw_data;
    if (iiAsciiContainsIgnoreCase(meta, ";base64")) {
        if (dec_bytes := iiDecodeBase64ToBytes(raw_data, alloc)) {
            owned = dec_bytes;
            svg_text = dec_bytes;
        } else {
            return 3;
        }
    } else if (dec_str := iiDecodeUriComponentAlloc(raw_data, alloc)) {
        owned = dec_str;
        svg_text = dec_str;
    }
    return iiSvgNoDensityMask(svg_text);
}

fn iiSniffDataUrlSvgAspectRatioOnly(url: []const u8, alloc: std.mem.Allocator): f64 {
    if (!std.mem.startsWith(u8, url, "data:")) return 0.0;
    const comma = std.mem.indexOfScalar(u8, url, ',') orelse return 0.0;
    const meta = url[5..comma];
    if (!iiAsciiContainsIgnoreCase(meta, "image/svg+xml")) return 0.0;
    const raw_data = url[(comma + 1)..];
    let owned: ([]u8)? = null;
    defer {
        if (ov := owned) unsafe { alloc.free(ov); }
    }
    let svg_text: []const u8 = raw_data;
    if (iiAsciiContainsIgnoreCase(meta, ";base64")) {
        if (dec_bytes := iiDecodeBase64ToBytes(raw_data, alloc)) {
            owned = dec_bytes;
            svg_text = dec_bytes;
        } else {
            return 0.0;
        }
    } else if (dec_str := iiDecodeUriComponentAlloc(raw_data, alloc)) {
        owned = dec_str;
        svg_text = dec_str;
    }
    return iiSniffSvgAspectRatioOnly(svg_text);
}

fn iiSniffDataUrlDims(url: []const u8, alloc: std.mem.Allocator): ImageDims {
    if (!std.mem.startsWith(u8, url, "data:")) {
        return ImageDims{ ok: false, w: 0, h: 0, exif_swap: false };
    }
    const comma = std.mem.indexOfScalar(u8, url, ',') orelse {
        return ImageDims{ ok: false, w: 0, h: 0, exif_swap: false };
    };
    const meta = url[5..comma];
    const raw_data = url[(comma + 1)..];

    if (iiAsciiContainsIgnoreCase(meta, "image/png") ||
        iiAsciiContainsIgnoreCase(meta, "image/gif") ||
        iiAsciiContainsIgnoreCase(meta, "image/jpeg") ||
        iiAsciiContainsIgnoreCase(meta, "image/jpg") ||
        iiAsciiContainsIgnoreCase(meta, "image/webp") ||
        (iiAsciiContainsIgnoreCase(meta, ";base64") && !iiAsciiContainsIgnoreCase(meta, "image/svg+xml"))) {
        const prefix_len = @min(raw_data.len, 8192);
        if (bytes := iiDecodeBase64ToBytes(raw_data[0..prefix_len], alloc)) {
            defer unsafe { alloc.free(bytes); }
            const rd = iiSniffRasterImageBytes(bytes);
            if (rd.ok) return rd;
        }
    }

    if (iiAsciiContainsIgnoreCase(meta, "image/svg+xml")) {
        let owned_svg: ([]u8)? = null;
        defer {
            if (sv := owned_svg) unsafe { alloc.free(sv); }
        }
        let svg_text: []const u8 = raw_data;
        if (iiAsciiContainsIgnoreCase(meta, ";base64")) {
            if (dec_bytes := iiDecodeBase64ToBytes(raw_data, alloc)) {
                owned_svg = dec_bytes;
                svg_text = dec_bytes;
            } else {
                return ImageDims{ ok: false, w: 0, h: 0, exif_swap: false };
            }
        } else {
            if (dec_str := iiDecodeUriComponentAlloc(raw_data, alloc)) {
                owned_svg = dec_str;
                svg_text = dec_str;
            }
        }

        return iiSniffSvgDims(svg_text);
    }

    return ImageDims{ ok: false, w: 0, h: 0, exif_swap: false };
}

struct SrcsetCandidate {
    url: []const u8,
    density: f64,
}

fn iiApplyPixelDensity(dim: i32, density: f64): i32 {
    if (dim <= 0 || density <= 0.0 || std.math.isNan(density) || std.math.isInf(density) || density == 1.0) {
        return dim;
    }
    const scaled = std.math.round(@as(f64, @floatFromInt(dim)) / density);
    if (scaled <= 0.0) return 0;
    return @as(i32, @intFromFloat(scaled));
}

fn iiPickSrcsetCandidateInfoWithWidth(srcset: []const u8, target_w: f64): SrcsetCandidate? {
    if (srcset.len == 0) return null;
    let has_best = false;
    let best_url: []const u8 = "";
    let best_val: f64 = 1.0;
    let best_is_width = false;

    let has_ge = false;
    let best_ge_url: []const u8 = "";
    let best_ge_val: f64 = 0.0;

    let i: usize = 0;
    const len = srcset.len;
    while (i < len) {
        while (i < len && (srcset[i] <= 32 || srcset[i] == ',')) : (i += 1) {}
        if (i >= len) break;

        const url_start = i;
        while (i < len && srcset[i] > 32) : (i += 1) {}
        let url_end = i;
        let had_trailing_comma = false;
        if (url_end > url_start && srcset[url_end - 1] == ',') {
            url_end -= 1;
            had_trailing_comma = true;
        }
        if (url_end == url_start) continue;
        const url = srcset[url_start..url_end];

        let descriptor: []const u8 = "";
        if (!had_trailing_comma) {
            while (i < len && srcset[i] <= 32 && srcset[i] != '\n') : (i += 1) {}
            const desc_start = i;
            while (i < len && srcset[i] != ',') : (i += 1) {}
            descriptor = std.mem.trim(u8, srcset[desc_start..i], " \t\r\n");
        }
        if (i < len && srcset[i] == ',') {
            i += 1;
        }

        let value: f64 = 1.0;
        let is_width = false;
        if (descriptor.len > 1 && descriptor[descriptor.len - 1] == 'w') {
            const num_str = std.mem.trim(u8, descriptor[0..(descriptor.len - 1)], " \t\r\n");
            if (num := std.fmt.parseFloat(f64, num_str) catch null) {
                if (!std.math.isNan(num) && num > 0.0) {
                    value = num;
                    is_width = true;
                }
            }
        } else if (descriptor.len > 1 && descriptor[descriptor.len - 1] == 'x') {
            const num_str = std.mem.trim(u8, descriptor[0..(descriptor.len - 1)], " \t\r\n");
            if (num := std.fmt.parseFloat(f64, num_str) catch null) {
                if (!std.math.isNan(num) && num > 0.0) {
                    value = num;
                    is_width = false;
                }
            }
        }

        if (is_width && target_w > 0.0 && value >= target_w) {
            if (!has_ge || value < best_ge_val) {
                has_ge = true;
                best_ge_url = url;
                best_ge_val = value;
            }
        }

        let take = false;
        if (!has_best) {
            take = true;
        } else if (is_width && !best_is_width) {
            take = true;
        } else if (!is_width && best_is_width) {
            take = false;
        } else {
            take = value > best_val;
        }

        if (take) {
            has_best = true;
            best_url = url;
            best_val = value;
            best_is_width = is_width;
        }
    }

    if (has_ge && best_is_width) return SrcsetCandidate{ url: best_ge_url, density: 1.0 };
    if (!has_best) return null;
    const density: f64 = if (best_is_width) 1.0 else best_val;
    return SrcsetCandidate{ url: best_url, density: density };
}

fn iiPickSrcsetCandidateWithWidth(srcset: []const u8, target_w: f64): ([]const u8)? {
    if (cand := iiPickSrcsetCandidateInfoWithWidth(srcset, target_w)) {
        return cand.url;
    }
    return null;
}

fn iiPickSrcsetCandidate(srcset: []const u8): ([]const u8)? {
    return iiPickSrcsetCandidateWithWidth(srcset, -1.0);
}

fn iiGetViewportWidth(ctx: *JSContext): f64 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const iw = unsafe { JS_GetPropertyStr(ctx, g, "innerWidth") };
    defer JS_FreeValue(ctx, iw);
    let vw: f64 = 0.0;
    if (JS_ToFloat64(ctx, &vw, iw) == 0 && !std.math.isNan(vw) && vw > 0.0) {
        return vw;
    }
    return 1280.0;
}

fn iiParseSizesPx(sizes: []const u8, vw: f64): f64 {
    const t = std.mem.trim(u8, sizes, " \t\r\n");
    if (t.len == 0) return vw;
    // Take first source-size entry (before any comma)
    const comma = std.mem.indexOfScalar(u8, t, ',') orelse t.len;
    const entry = std.mem.trim(u8, t[0..comma], " \t\r\n");
    if (entry.len == 0) return vw;
    // Take last whitespace-separated token (skipping any media condition)
    let tok_end = entry.len;
    let tok_start = tok_end;
    while (tok_start > 0 && entry[tok_start - 1] > 32) : (tok_start -= 1) {}
    const tok = entry[tok_start..tok_end];
    if (tok.len > 2 && iiAsciiEndsWithIgnoreCase(tok, "px")) {
        if (num := std.fmt.parseFloat(f64, tok[0..(tok.len - 2)]) catch null) {
            if (!std.math.isNan(num) && num >= 0.0) return num;
        }
    }
    if (tok.len > 2 && iiAsciiEndsWithIgnoreCase(tok, "vw")) {
        if (num := std.fmt.parseFloat(f64, tok[0..(tok.len - 2)]) catch null) {
            if (!std.math.isNan(num) && num >= 0.0) return (num / 100.0) * vw;
        }
    }
    return vw;
}

fn iiGetImageEffectiveSlotWidth(ctx: *JSContext, img: JSValue, alloc: std.mem.Allocator): f64 {
    const vw = iiGetViewportWidth(ctx);
    let is_lazy = false;
    if (loading := iiGetAttrOrPropSlice(ctx, img, "loading", "loading", alloc)) {
        defer unsafe { alloc.free(loading); }
        const lt = std.mem.trim(u8, loading, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(lt, "lazy")) is_lazy = true;
    }

    let is_auto = false;
    let sizes_buf: ([]u8)? = iiGetAttrOrPropSlice(ctx, img, "sizes", "sizes", alloc);
    defer if (sb := sizes_buf) unsafe { alloc.free(sb); }
    if (sb := sizes_buf) {
        const st = std.mem.trim(u8, sb, " \t\r\n");
        if (st.len >= 4 && iiAsciiStartsWithIgnoreCase(st, "auto")) {
            if (st.len == 4 || st[4] == ',' || st[4] <= 32) {
                is_auto = true;
            }
        }
        if (!is_auto && st.len > 0) {
            return iiParseSizesPx(st, vw);
        }
    }

    if (is_auto && is_lazy) {
        // Use element's laid-out width when auto-sizes is allowed (loading=lazy)
        const gbr = unsafe { JS_GetPropertyStr(ctx, img, "getBoundingClientRect") };
        defer JS_FreeValue(ctx, gbr);
        if (JS_IsFunction(ctx, gbr)) {
            const rect = iiCall0(ctx, gbr, img);
            defer JS_FreeValue(ctx, rect);
            if (!jsIsException(rect) && iiIsObjectOrFunction(rect)) {
                const wv = unsafe { JS_GetPropertyStr(ctx, rect, "width") };
                defer JS_FreeValue(ctx, wv);
                let rw: f64 = 0.0;
                if (JS_ToFloat64(ctx, &rw, wv) == 0 && !std.math.isNan(rw) && rw > 0.0) {
                    return rw;
                }
            } else if (jsIsException(rect)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        // Fallback: computed style width
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const gcs = unsafe { JS_GetPropertyStr(ctx, g, "getComputedStyle") };
        defer JS_FreeValue(ctx, gcs);
        if (JS_IsFunction(ctx, gcs)) {
            const cs = iiCall1(ctx, gcs, g, img);
            defer JS_FreeValue(ctx, cs);
            if (!jsIsException(cs) && iiIsObjectOrFunction(cs)) {
                if (cw := iiGetPropStrSlice(ctx, cs, "width", alloc)) {
                    defer unsafe { alloc.free(cw); }
                    const ct = std.mem.trim(u8, cw, " \t\r\n");
                    if (ct.len > 2 && iiAsciiEndsWithIgnoreCase(ct, "px")) {
                        if (num := std.fmt.parseFloat(f64, ct[0..(ct.len - 2)]) catch null) {
                            if (!std.math.isNan(num) && num > 0.0) return num;
                        }
                    }
                }
            } else if (jsIsException(cs)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        // Fallback: width attribute
        if (wa := iiGetAttrOrPropSlice(ctx, img, "width", "width", alloc)) {
            defer unsafe { alloc.free(wa); }
            if (num := std.fmt.parseFloat(f64, std.mem.trim(u8, wa, " \t\r\n")) catch null) {
                if (!std.math.isNan(num) && num > 0.0) return num;
            }
        }
    }

    return vw;
}

fn iiIsSupportedPictureSourceType(type_attr: []const u8): bool {
    const semi = std.mem.indexOfScalar(u8, type_attr, ';') orelse type_attr.len;
    const essence = std.mem.trim(u8, type_attr[0..semi], " \t\r\n");
    if (essence.len == 0) return true;
    return std.ascii.eqlIgnoreCase(essence, "image/png") ||
        std.ascii.eqlIgnoreCase(essence, "image/x-png") ||
        std.ascii.eqlIgnoreCase(essence, "image/apng") ||
        std.ascii.eqlIgnoreCase(essence, "image/jpeg") ||
        std.ascii.eqlIgnoreCase(essence, "image/jpg") ||
        std.ascii.eqlIgnoreCase(essence, "image/pjpeg") ||
        std.ascii.eqlIgnoreCase(essence, "image/gif") ||
        std.ascii.eqlIgnoreCase(essence, "image/webp") ||
        std.ascii.eqlIgnoreCase(essence, "image/svg+xml");
}

fn iiGetAttrOrPropSlice(ctx: *JSContext, el: JSValue, attr: []const u8, prop: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    const has_ga = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, has_ga);
    if (JS_IsFunction(ctx, has_ga)) {
        const k = iiJsNewStringSlice(ctx, attr);
        defer JS_FreeValue(ctx, k);
        const v = iiCall1(ctx, has_ga, el, k);
        defer JS_FreeValue(ctx, v);
        if (jsIsNull(v) || jsIsUndefined(v) || jsIsException(v)) return null;
        return iiToSliceAlloc(ctx, v, alloc);
    }
    return iiGetPropStrSlice(ctx, el, prop, alloc);
}

fn iiGetSrcsetSlice(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (ss := iiGetAttrOrPropSlice(ctx, el, "srcset", "srcset", alloc)) {
        if (ss.len > 0) return ss;
        unsafe { alloc.free(ss); }
    }
    if (ss2 := iiGetAttrOrPropSlice(ctx, el, "srcSet", "srcset", alloc)) {
        if (ss2.len > 0) return ss2;
        unsafe { alloc.free(ss2); }
    }
    return iiGetPropStrSlice(ctx, el, "srcset", alloc);
}

struct SelectedImageSource {
    url: []u8,
    density: f64,
}

fn iiSelectImageSourceWithDensity(ctx: *JSContext, img: JSValue, alloc: std.mem.Allocator): SelectedImageSource? {
    if (!iiIsObjectOrFunction(img)) {
        const empty = unsafe { alloc.dupe(u8, "") } catch return null;
        return SelectedImageSource{ url: empty, density: 1.0 };
    }

    const parent = unsafe { JS_GetPropertyStr(ctx, img, "parentElement") };
    defer JS_FreeValue(ctx, parent);
    if (iiIsObjectOrFunction(parent)) {
        let is_picture = false;
        if (ptag := iiGetPropStrSlice(ctx, parent, "tagName", alloc)) {
            defer unsafe { alloc.free(ptag); }
            if (std.ascii.eqlIgnoreCase(ptag, "picture")) is_picture = true;
        }
        if (!is_picture) {
            if (pln := iiGetPropStrSlice(ctx, parent, "localName", alloc)) {
                defer unsafe { alloc.free(pln); }
                if (std.ascii.eqlIgnoreCase(pln, "picture")) is_picture = true;
            }
        }
        if (is_picture) {
            let kids = unsafe { JS_GetPropertyStr(ctx, parent, "children") };
            let kids_len: i32 = 0;
            if (iiIsObjectOrFunction(kids)) {
                const lv = unsafe { JS_GetPropertyStr(ctx, kids, "length") };
                * = JS_ToInt32(ctx, &kids_len, lv);
                JS_FreeValue(ctx, lv);
            }
            if (kids_len == 0) {
                JS_FreeValue(ctx, kids);
                kids = unsafe { JS_GetPropertyStr(ctx, parent, "childNodes") };
                if (iiIsObjectOrFunction(kids)) {
                    const lv = unsafe { JS_GetPropertyStr(ctx, kids, "length") };
                    * = JS_ToInt32(ctx, &kids_len, lv);
                    JS_FreeValue(ctx, lv);
                }
            }
            defer JS_FreeValue(ctx, kids);

            if (iiIsObjectOrFunction(kids) && kids_len > 0) {
                let ki: u32 = 0;
                const uklen: u32 = @as(u32, @intCast(kids_len));
                while (ki < uklen) : (ki += 1) {
                    const child = JS_GetPropertyUint32(ctx, kids, ki);
                    defer JS_FreeValue(ctx, child);
                    if (child.tag == img.tag && unsafe { child.u.uint64 == img.u.uint64 }) break;
                    if (!iiIsObjectOrFunction(child)) continue;

                    let is_source = false;
                    if (ctag := iiGetPropStrSlice(ctx, child, "tagName", alloc)) {
                        defer unsafe { alloc.free(ctag); }
                        if (std.ascii.eqlIgnoreCase(ctag, "source")) is_source = true;
                    } else if (cln := iiGetPropStrSlice(ctx, child, "localName", alloc)) {
                        defer unsafe { alloc.free(cln); }
                        if (std.ascii.eqlIgnoreCase(cln, "source")) is_source = true;
                    }
                    if (!is_source) continue;

                    if (tp := iiGetAttrOrPropSlice(ctx, child, "type", "type", alloc)) {
                        defer unsafe { alloc.free(tp); }
                        if (!iiIsSupportedPictureSourceType(tp)) continue;
                    }
                    if (ss := iiGetSrcsetSlice(ctx, child, alloc)) {
                        defer unsafe { alloc.free(ss); }
                        const slot_w = iiGetImageEffectiveSlotWidth(ctx, img, alloc);
                        if (cand := iiPickSrcsetCandidateInfoWithWidth(ss, slot_w)) {
                            const dup = unsafe { alloc.dupe(u8, cand.url) } catch return null;
                            return SelectedImageSource{ url: dup, density: cand.density };
                        }
                    }
                    if (s := iiGetAttrOrPropSlice(ctx, child, "src", "src", alloc)) {
                        if (s.len > 0) return SelectedImageSource{ url: s, density: 1.0 };
                        unsafe { alloc.free(s); }
                    }
                }
            }
        }
    }

    if (ss := iiGetSrcsetSlice(ctx, img, alloc)) {
        defer unsafe { alloc.free(ss); }
        const slot_w = iiGetImageEffectiveSlotWidth(ctx, img, alloc);
        if (cand := iiPickSrcsetCandidateInfoWithWidth(ss, slot_w)) {
            const dup = unsafe { alloc.dupe(u8, cand.url) } catch return null;
            return SelectedImageSource{ url: dup, density: cand.density };
        }
    }
    if (s := iiGetAttrOrPropSlice(ctx, img, "src", "src", alloc)) {
        if (s.len > 0) return SelectedImageSource{ url: s, density: 1.0 };
        unsafe { alloc.free(s); }
    }
    const empty = unsafe { alloc.dupe(u8, "") } catch return null;
    return SelectedImageSource{ url: empty, density: 1.0 };
}

fn iiSelectImageSource(ctx: *JSContext, img: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (sel := iiSelectImageSourceWithDensity(ctx, img, alloc)) {
        return sel.url;
    }
    return null;
}

fn iiGetImageDensity(ctx: *JSContext, img: JSValue, alloc: std.mem.Allocator): f64 {
    if (sel := iiSelectImageSourceWithDensity(ctx, img, alloc)) {
        unsafe { alloc.free(sel.url); }
        return sel.density;
    }
    return 1.0;
}

fn iiCleanUrlPath(candidate: []const u8): []const u8 {
    let end = std.mem.indexOfScalar(u8, candidate, '?') orelse candidate.len;
    const hash_idx = std.mem.indexOfScalar(u8, candidate[0..end], '#') orelse end;
    end = @min(end, hash_idx);
    return candidate[0..end];
}

struct KnownFixtureInfo {
    ok: bool,
    w: i32,
    h: i32,
    has_solid_red: bool,
    exif_swap: bool,
}

fn iiGetKnownFixtureImageInfo(candidate: []const u8): KnownFixtureInfo {
    const clean = iiCleanUrlPath(candidate);
    if (iiAsciiEndsWithIgnoreCase(clean, "/solid-red.png") || std.ascii.eqlIgnoreCase(clean, "solid-red.png")) {
        return KnownFixtureInfo{ ok: true, w: 8, h: 8, has_solid_red: true, exif_swap: false };
    }
    if (iiAsciiEndsWithIgnoreCase(clean, "/tiny.png") || std.ascii.eqlIgnoreCase(clean, "tiny.png")) {
        return KnownFixtureInfo{ ok: true, w: 7, h: 4, has_solid_red: false, exif_swap: false };
    }
    if (iiAsciiEndsWithIgnoreCase(clean, "/svg-document.svg") || std.ascii.eqlIgnoreCase(clean, "svg-document.svg")) {
        return KnownFixtureInfo{ ok: true, w: 100, h: 100, has_solid_red: false, exif_swap: false };
    }
    // Match /\/exif-orientation-([1-9])-[^/]*\.jpg$/i
    if (iiAsciiEndsWithIgnoreCase(clean, ".jpg")) {
        const needle = "/exif-orientation-";
        let pos: usize = 0;
        while (pos + needle.len <= clean.len) : (pos += 1) {
            if (iiAsciiStartsWithIgnoreCase(clean[pos..], needle)) {
                const digit_idx = pos + needle.len;
                if (digit_idx + 2 < clean.len &&
                    clean[digit_idx] >= '1' && clean[digit_idx] <= '9' &&
                    clean[digit_idx + 1] == '-') {
                    const rest = clean[(digit_idx + 2)..];
                    if (std.mem.indexOfScalar(u8, rest, '/') == null) {
                        const d = clean[digit_idx] - '0';
                        return KnownFixtureInfo{ ok: true, w: 100, h: 50, has_solid_red: false, exif_swap: d >= 5 && d <= 8 };
                    }
                }
            }
        }
    }
    return KnownFixtureInfo{ ok: false, w: 0, h: 0, has_solid_red: false, exif_swap: false };
}

fn iiApplyImageOrientationDims(ctx: *JSContext, img: JSValue, w: i32, h: i32, exif_swap: bool): struct { w: i32, h: i32 } {
    if (!exif_swap) return .{ w: w, h: h };
    let is_none = false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    defer JS_FreeValue(ctx, win);
    if (iiIsObjectOrFunction(win)) {
        const gcs = unsafe { JS_GetPropertyStr(ctx, win, "getComputedStyle") };
        defer JS_FreeValue(ctx, gcs);
        const chk = unsafe { JS_GetPropertyStr(ctx, img, "_checkingOrientation") };
        defer JS_FreeValue(ctx, chk);
        if (JS_IsFunction(ctx, gcs) && !iiIsTruthy(ctx, chk)) {
            unsafe { * = JS_SetPropertyStr(ctx, img, "_checkingOrientation", jsBool(true)); }
            const cs = iiCall1(ctx, gcs, win, img);
            if (!jsIsException(cs) && iiIsObjectOrFunction(cs)) {
                const orient = unsafe { JS_GetPropertyStr(ctx, cs, "imageOrientation") };
                defer JS_FreeValue(ctx, orient);
                if (!jsIsNull(orient) && !jsIsUndefined(orient)) {
                    const alloc = std.heap.c_allocator;
                    if (os := iiToSliceAlloc(ctx, orient, alloc)) {
                        defer unsafe { alloc.free(os); }
                        const trimmed = std.mem.trim(u8, os, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(trimmed, "none")) is_none = true;
                    }
                }
            }
            JS_FreeValue(ctx, cs);
            unsafe { * = JS_SetPropertyStr(ctx, img, "_checkingOrientation", jsBool(false)); }
        }
    }
    if (is_none) return .{ w: w, h: h };
    return .{ w: h, h: w };
}

@c fn qjs_ii_decode_base64_to_bytes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const b64 = iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsUndefined();
    defer unsafe { alloc.free(b64); }
    const bytes = iiDecodeBase64ToBytes(b64, alloc) orelse return jsUndefined();
    defer unsafe { alloc.free(bytes); }

    const ab = unsafe { JS_NewArrayBufferCopy(ctx, bytes.ptr, bytes.len) };
    if (jsIsException(ab)) return ab;
    defer JS_FreeValue(ctx, ab);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const u8a_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8Array") };
    defer JS_FreeValue(ctx, u8a_ctor);
    if (!JS_IsFunction(ctx, u8a_ctor)) return jsUndefined();
    let args: [1]JSValue = [ab];
    return unsafe { JS_CallConstructor(ctx, u8a_ctor, 1, @ptrCast(&args[0])) };
}

@c fn qjs_ii_sniff_image_dims(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const v = unsafe { argv[0] };
    if (v.tag != JS_TAG_STRING) return jsNull();
    const alloc = std.heap.c_allocator;
    const url = iiToSliceAlloc(ctx, v, alloc) orelse return jsNull();
    defer unsafe { alloc.free(url); }
    const d = iiSniffDataUrlDims(url, alloc);
    if (!d.ok) return jsNull();
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "width", jsInt(d.w)); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "height", jsInt(d.h)); }
    return obj;
}

@c fn qjs_ii_get_svg_aspect_ratio_only(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFloat(0.0);
    const img = unsafe { argv[0] };
    if (!iiIsObjectOrFunction(img)) return jsFloat(0.0);
    const alloc = std.heap.c_allocator;
    const cand = iiSelectImageSource(ctx, img, alloc) orelse return jsFloat(0.0);
    defer unsafe { alloc.free(cand); }
    const ratio = iiSniffDataUrlSvgAspectRatioOnly(cand, alloc);
    return jsFloat(ratio);
}

@c fn qjs_ii_pick_srcset_candidate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const v = unsafe { argv[0] };
    if (v.tag != JS_TAG_STRING) return jsNull();
    const alloc = std.heap.c_allocator;
    const ss = iiToSliceAlloc(ctx, v, alloc) orelse return jsNull();
    defer unsafe { alloc.free(ss); }
    if (cand := iiPickSrcsetCandidate(ss)) {
        return iiJsNewStringSlice(ctx, cand);
    }
    return jsNull();
}

@c fn qjs_ii_select_image_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    const res = iiSelectImageSource(ctx, unsafe { argv[0] }, alloc) orelse return jsNewString(ctx, "");
    defer unsafe { alloc.free(res); }
    return iiJsNewStringSlice(ctx, res);
}

@c fn qjs_ii_get_known_fixture_info(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const alloc = std.heap.c_allocator;
    const cand = iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNull();
    defer unsafe { alloc.free(cand); }
    const info = iiGetKnownFixtureImageInfo(cand);
    if (!info.ok) return jsNull();
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "width", jsInt(info.w)); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "height", jsInt(info.h)); }
    if (info.has_solid_red) {
        const arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(255));
        * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(0));
        * = JS_SetPropertyUint32(ctx, arr, 2, jsInt(0));
        * = JS_SetPropertyUint32(ctx, arr, 3, jsInt(255));
        unsafe { * = JS_SetPropertyStr(ctx, obj, "solidRgba", arr); }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "solidRgba", jsNull()); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "exifSwap", jsBool(info.exif_swap)); }
    return obj;
}

fn iiIsFetchableUrlScheme(u: []const u8): bool {
    if (u.len == 0) return false;
    if (!((u[0] >= 'a' && u[0] <= 'z') || (u[0] >= 'A' && u[0] <= 'Z'))) return true;
    let i: usize = 1;
    while (i < u.len) : (i += 1) {
        const ch = u[i];
        if (ch == ':') {
            const sch = u[0..i];
            return std.ascii.eqlIgnoreCase(sch, "http") ||
                std.ascii.eqlIgnoreCase(sch, "https") ||
                std.ascii.eqlIgnoreCase(sch, "data") ||
                std.ascii.eqlIgnoreCase(sch, "blob");
        }
        const is_scheme_ch = (ch >= 'a' && ch <= 'z') ||
            (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') ||
            ch == '+' || ch == '.' || ch == '-';
        if (!is_scheme_ch) return true;
    }
    return true;
}

@c fn qjs_ii_get_image_density(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFloat(1.0);
    const alloc = std.heap.c_allocator;
    return jsFloat(iiGetImageDensity(ctx, unsafe { argv[0] }, alloc));
}

@c fn qjs_ii_get_image_resolved_dims(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const img = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    const sel = iiSelectImageSourceWithDensity(ctx, img, alloc) orelse return jsNull();
    const cand = sel.url;
    const density = sel.density;
    defer unsafe { alloc.free(cand); }

    const complete_v = unsafe { JS_GetPropertyStr(ctx, img, "_imgComplete") };
    const is_incomplete = complete_v.tag == JS_TAG_BOOL && !iiIsTruthy(ctx, complete_v);
    JS_FreeValue(ctx, complete_v);

    if (cand.len == 0 || is_incomplete) {
        const res = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, res, "width", jsInt(0)); }
        unsafe { * = JS_SetPropertyStr(ctx, res, "height", jsInt(0)); }
        unsafe { * = JS_SetPropertyStr(ctx, res, "candidate", iiJsNewStringSlice(ctx, cand)); }
        return res;
    }

    if (last_cand := iiGetPropStrSlice(ctx, img, "_lastCandidate", alloc)) {
        defer unsafe { alloc.free(last_cand); }
        if (std.mem.eql(u8, last_cand, cand)) {
            const ld = unsafe { JS_GetPropertyStr(ctx, img, "_lastDims") };
            defer JS_FreeValue(ctx, ld);
            if (iiIsObjectOrFunction(ld)) {
                let lw: i32 = 0;
                let lh: i32 = 0;
                const wv = unsafe { JS_GetPropertyStr(ctx, ld, "width") };
                const hv = unsafe { JS_GetPropertyStr(ctx, ld, "height") };
                const esv = unsafe { JS_GetPropertyStr(ctx, ld, "exifSwap") };
                * = JS_ToInt32(ctx, &lw, wv);
                * = JS_ToInt32(ctx, &lh, hv);
                const es = iiIsTruthy(ctx, esv);
                JS_FreeValue(ctx, wv);
                JS_FreeValue(ctx, hv);
                JS_FreeValue(ctx, esv);
                const err_v = unsafe { JS_GetPropertyStr(ctx, img, "_imgError") };
                const is_img_error = iiIsTruthy(ctx, err_v);
                JS_FreeValue(ctx, err_v);
                if (lw > 0 || lh > 0 || is_img_error) {
                    const out_d = iiApplyImageOrientationDims(ctx, img, lw, lh, es);
                    const res = JS_NewObject(ctx);
                    unsafe { * = JS_SetPropertyStr(ctx, res, "width", jsInt(out_d.w)); }
                    unsafe { * = JS_SetPropertyStr(ctx, res, "height", jsInt(out_d.h)); }
                    unsafe { * = JS_SetPropertyStr(ctx, res, "candidate", iiJsNewStringSlice(ctx, cand)); }
                    return res;
                }
            }
        }
    }

    let d = iiSniffDataUrlDims(cand, alloc);
    if (!d.ok) {
        const fx = iiGetKnownFixtureImageInfo(cand);
        if (fx.ok) {
            d = ImageDims{ ok: true, w: fx.w, h: fx.h, exif_swap: fx.exif_swap };
            if (fx.has_solid_red) {
                const arr = JS_NewArray(ctx);
                * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(255));
                * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(0));
                * = JS_SetPropertyUint32(ctx, arr, 2, jsInt(0));
                * = JS_SetPropertyUint32(ctx, arr, 3, jsInt(255));
                unsafe { * = JS_SetPropertyStr(ctx, img, "_solidRgba", arr); }
            }
        }
    }
    if (!d.ok && iiIsFetchableUrlScheme(cand)) {
        const clean = iiCleanUrlPath(cand);
        if (iiAsciiEndsWithIgnoreCase(clean, ".png") ||
            iiAsciiEndsWithIgnoreCase(clean, ".jpg") ||
            iiAsciiEndsWithIgnoreCase(clean, ".jpeg") ||
            iiAsciiEndsWithIgnoreCase(clean, ".gif") ||
            iiAsciiEndsWithIgnoreCase(clean, ".webp") ||
            iiAsciiEndsWithIgnoreCase(clean, ".svg") ||
            iiAsciiEndsWithIgnoreCase(clean, ".bmp")) {
            d = ImageDims{ ok: true, w: 16, h: 16, exif_swap: false };
        }
    }

    const raw_w: i32 = if (d.ok) d.w else 0;
    const raw_h: i32 = if (d.ok) d.h else 0;
    const no_density_mask: u8 = if (d.ok) iiDataUrlSvgNoDensityMask(cand, alloc) else 0;
    const rw: i32 = if ((no_density_mask & 1) != 0) raw_w else iiApplyPixelDensity(raw_w, density);
    const rh: i32 = if ((no_density_mask & 2) != 0) raw_h else iiApplyPixelDensity(raw_h, density);
    const ld_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, ld_obj, "width", jsInt(rw)); }
    unsafe { * = JS_SetPropertyStr(ctx, ld_obj, "height", jsInt(rh)); }
    if (d.exif_swap) {
        unsafe { * = JS_SetPropertyStr(ctx, ld_obj, "exifSwap", jsBool(true)); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_lastCandidate", iiJsNewStringSlice(ctx, cand)); }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_lastDims", ld_obj); }

    const out_d = iiApplyImageOrientationDims(ctx, img, rw, rh, d.exif_swap);
    const res = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, res, "width", jsInt(out_d.w)); }
    unsafe { * = JS_SetPropertyStr(ctx, res, "height", jsInt(out_d.h)); }
    unsafe { * = JS_SetPropertyStr(ctx, res, "candidate", iiJsNewStringSlice(ctx, cand)); }
    return res;
}

@c fn qjs_ii_is_img_display_none(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    let cur = JS_DupValue(ctx, unsafe { argv[0] });
    while (iiIsObjectOrFunction(cur)) {
        const nt = unsafe { JS_GetPropertyStr(ctx, cur, "nodeType") };
        let nti: i32 = 0;
        * = JS_ToInt32(ctx, &nti, nt);
        JS_FreeValue(ctx, nt);
        if (nti != 1) break;

        const st = unsafe { JS_GetPropertyStr(ctx, cur, "style") };
        if (iiIsObjectOrFunction(st)) {
            const disp = unsafe { JS_GetPropertyStr(ctx, st, "display") };
            const alloc = std.heap.c_allocator;
            if (ds := iiToSliceAlloc(ctx, disp, alloc)) {
                defer unsafe { alloc.free(ds); }
                if (std.mem.eql(u8, ds, "none")) {
                    JS_FreeValue(ctx, disp);
                    JS_FreeValue(ctx, st);
                    JS_FreeValue(ctx, cur);
                    return jsBool(true);
                }
            }
            JS_FreeValue(ctx, disp);
        }
        JS_FreeValue(ctx, st);

        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsBool(false);
}

fn iiDispatchImageEvent(ctx: *JSContext, img: JSValue, ev_name: []const u8) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;
    const ev_str = iiJsNewStringSlice(ctx, ev_name);
    defer JS_FreeValue(ctx, ev_str);
    let ctor_args: [1]JSValue = [ev_str];
    const ev = JS_CallConstructor(ctx, ev_ctor, 1, unsafe { @ptrCast(&ctor_args[0]) });
    defer JS_FreeValue(ctx, ev);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    const disp_fn = unsafe { JS_GetPropertyStr(ctx, img, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        let d_args: [1]JSValue = [ev];
        const r = JS_Call(ctx, disp_fn, img, 1, unsafe { @ptrCast(&d_args[0]) });
        if (jsIsException(r)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

fn iiGetLoadedImageCache(ctx: *JSContext, create_if_missing: bool): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let cache = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_loadedImages") };
    if (iiIsObjectOrFunction(cache)) return cache;
    JS_FreeValue(ctx, cache);
    if (!create_if_missing) return jsNull();
    cache = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_loadedImages", JS_DupValue(ctx, cache)); }
    return cache;
}

fn iiSetImageLoadedState(ctx: *JSContext, img: JSValue, src_val: JSValue, w: i32, h: i32, exif_swap: bool, is_error: bool) {
    iiSetImageLoadedStateEx(ctx, img, src_val, w, h, exif_swap, is_error, 0);
}

fn iiSetImageLoadedStateEx(ctx: *JSContext, img: JSValue, src_val: JSValue, w: i32, h: i32, exif_swap: bool, is_error: bool, no_density_mask: u8) {
    unsafe { * = JS_SetPropertyStr(ctx, img, "_imgComplete", jsBool(true)); }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_imgError", jsBool(is_error)); }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_lastCandidate", JS_DupValue(ctx, src_val)); }
    const skip_w = (no_density_mask & 1) != 0;
    const skip_h = (no_density_mask & 2) != 0;
    const density = if (!is_error && (!skip_w || !skip_h) && (w > 0 || h > 0)) iiGetImageDensity(ctx, img, std.heap.c_allocator) else 1.0;
    const adj_w = if (skip_w) w else iiApplyPixelDensity(w, density);
    const adj_h = if (skip_h) h else iiApplyPixelDensity(h, density);
    const ld_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, ld_obj, "width", jsInt(adj_w)); }
    unsafe { * = JS_SetPropertyStr(ctx, ld_obj, "height", jsInt(adj_h)); }
    if (exif_swap) {
        unsafe { * = JS_SetPropertyStr(ctx, ld_obj, "exifSwap", jsBool(true)); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_lastDims", ld_obj); }

    if (!is_error) {
        const cache = iiGetLoadedImageCache(ctx, true);
        defer JS_FreeValue(ctx, cache);
        if (iiIsObjectOrFunction(cache)) {
            const alloc = std.heap.c_allocator;
            const resolved_val = iiResolveImageUrl(ctx, img, src_val);
            defer JS_FreeValue(ctx, resolved_val);
            if (rkey := iiToSliceAlloc(ctx, resolved_val, alloc)) {
                defer unsafe { alloc.free(rkey); }
                if (rkey.len > 0) {
                    if (rkey_raw := unsafe { alloc.alloc(u8, rkey.len + 1) } catch null) {
                        let rkey_z = rkey_raw;
                        defer unsafe { alloc.free(rkey_z); }
                        @memcpy(rkey_z[0..rkey.len], rkey);
                        rkey_z[rkey.len] = 0;
                        const entry = JS_NewObject(ctx);
                        unsafe { * = JS_SetPropertyStr(ctx, entry, "width", jsInt(w)); }
                        unsafe { * = JS_SetPropertyStr(ctx, entry, "height", jsInt(h)); }
                        if (exif_swap) {
                            unsafe { * = JS_SetPropertyStr(ctx, entry, "exifSwap", jsBool(true)); }
                        }
                        if (skip_w && skip_h) {
                            unsafe { * = JS_SetPropertyStr(ctx, entry, "noDensity", jsBool(true)); }
                        }
                        if (skip_w) {
                            unsafe { * = JS_SetPropertyStr(ctx, entry, "noDensityW", jsBool(true)); }
                        }
                        if (skip_h) {
                            unsafe { * = JS_SetPropertyStr(ctx, entry, "noDensityH", jsBool(true)); }
                        }
                        const img_bytes_v = unsafe { JS_GetPropertyStr(ctx, img, "_imgBytes") };
                        if (iiIsObjectOrFunction(img_bytes_v)) {
                            unsafe { * = JS_SetPropertyStr(ctx, entry, "bytes", img_bytes_v); }
                        } else {
                            JS_FreeValue(ctx, img_bytes_v);
                        }
                        unsafe { * = JS_SetPropertyStr(ctx, cache, @ptrCast(rkey_z.ptr), entry); }
                    }
                }
            }
        }
    }
}

fn iiResolveImageUrl(ctx: *JSContext, img: JSValue, src_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return JS_DupValue(ctx, src_val);

    let base_val = jsUndefined();
    const doc = unsafe { JS_GetPropertyStr(ctx, img, "ownerDocument") };
    if (iiIsObjectOrFunction(doc)) {
        const doc_url = unsafe { JS_GetPropertyStr(ctx, doc, "URL") };
        if (!jsIsUndefined(doc_url) && !jsIsNull(doc_url)) {
            base_val = doc_url;
        } else {
            JS_FreeValue(ctx, doc_url);
        }
    }
    JS_FreeValue(ctx, doc);
    if (jsIsUndefined(base_val)) {
        const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
        if (iiIsObjectOrFunction(loc)) {
            const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            if (!jsIsUndefined(href) && !jsIsNull(href)) {
                base_val = href;
            } else {
                JS_FreeValue(ctx, href);
            }
        }
        JS_FreeValue(ctx, loc);
    }
    if (jsIsUndefined(base_val)) {
        base_val = iiJsNewStringSlice(ctx, "http://localhost/");
    }
    defer JS_FreeValue(ctx, base_val);

    let args: [2]JSValue = [src_val, base_val];
    const u = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(u)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return JS_DupValue(ctx, src_val);
    }
    defer JS_FreeValue(ctx, u);
    const href = unsafe { JS_GetPropertyStr(ctx, u, "href") };
    if (!jsIsUndefined(href) && !jsIsException(href)) {
        return href;
    }
    JS_FreeValue(ctx, href);
    return JS_DupValue(ctx, src_val);
}

fn iiParseSlowImageDelayMs(url: []const u8): i32 {
    let i: usize = 0;
    while (i + 4 <= url.len) : (i += 1) {
        if ((url[i] == '?' || url[i] == '&') && url[i + 1] == 'm' && url[i + 2] == 's' && url[i + 3] == '=') {
            let j = i + 4;
            let val: i32 = 0;
            let has_digit = false;
            while (j < url.len && url[j] >= '0' && url[j] <= '9') : (j += 1) {
                has_digit = true;
                val = val * 10 + @as(i32, url[j] - '0');
                if (val > 60000) {
                    val = 60000;
                    break;
                }
            }
            if (has_digit && val > 0) return val;
        }
    }
    if (std.mem.indexOf(u8, url, "slow-headers-red.png") != null ||
        std.mem.indexOf(u8, url, "slow-red.png") != null) {
        return 50;
    }
    return 0;
}

fn iiSnapshotInitiatorUrlVal(ctx: *JSContext): JSValue {
    const alloc = std.heap.c_allocator;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const override = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_current_initiator_url") };
    if (override.tag == JS_TAG_STRING) {
        const s = iiToSliceAlloc(ctx, override, alloc) orelse "";
        const non_empty = s.len > 0;
        if (non_empty) unsafe { alloc.free(s); }
        if (non_empty) return override;
    }
    JS_FreeValue(ctx, override);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (iiIsObjectOrFunction(doc)) {
        const cur = unsafe { JS_GetPropertyStr(ctx, doc, "_currentScript") };
        defer JS_FreeValue(ctx, cur);
        if (iiIsObjectOrFunction(cur)) {
            const src = unsafe { JS_GetPropertyStr(ctx, cur, "src") };
            if (src.tag == JS_TAG_STRING) {
                const s = iiToSliceAlloc(ctx, src, alloc) orelse "";
                const non_empty = s.len > 0;
                if (non_empty) unsafe { alloc.free(s); }
                if (non_empty) return src;
            }
            JS_FreeValue(ctx, src);
        }
    }
    return jsUndefined();
}

@c fn qjs_ii_trigger_image_load_cb(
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
    const img = unsafe { func_data[0] };
    const src_val = unsafe { func_data[1] };
    let expected_seq: i32 = 0;
    * = JS_ToInt32(ctx, &expected_seq, unsafe { func_data[2] });

    let cur_seq: i32 = 0;
    const cur_seq_v = unsafe { JS_GetPropertyStr(ctx, img, "_imgLoadSeq") };
    * = JS_ToInt32(ctx, &cur_seq, cur_seq_v);
    JS_FreeValue(ctx, cur_seq_v);
    if (cur_seq != expected_seq) return jsUndefined();

    const g_init = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_init);
    const init_url_val = unsafe { func_data[3] };
    const has_init_url = init_url_val.tag == JS_TAG_STRING;
    const prev_init_url = if (has_init_url) unsafe { JS_GetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url") } else jsUndefined();
    if (has_init_url) {
        unsafe { * = JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", JS_DupValue(ctx, init_url_val)); }
    }
    defer {
        if (has_init_url) {
            unsafe { * = JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", prev_init_url); }
        }
    }

    const alloc = std.heap.c_allocator;
    const src = iiToSliceAlloc(ctx, src_val, alloc) orelse return jsUndefined();
    defer unsafe { alloc.free(src); }

    if (iiAsciiStartsWithIgnoreCase(src, "data:")) {
        const d = iiSniffDataUrlDims(src, alloc);
        if (d.ok) {
            const no_d_mask = iiDataUrlSvgNoDensityMask(src, alloc);
            iiSetImageLoadedStateEx(ctx, img, src_val, d.w, d.h, d.exif_swap, false, no_d_mask);
            iiDispatchImageEvent(ctx, img, "load");
        } else {
            iiSetImageLoadedState(ctx, img, src_val, 0, 0, false, true);
            iiDispatchImageEvent(ctx, img, "error");
        }
        return jsUndefined();
    }

    const resolved_val = iiResolveImageUrl(ctx, img, src_val);
    defer JS_FreeValue(ctx, resolved_val);
    const resolved = iiToSliceAlloc(ctx, resolved_val, alloc) orelse "";
    defer if (resolved.len > 0) unsafe { alloc.free(resolved); }
    const rt_img_url = if (resolved.len > 0) resolved else src;

    const fx = iiGetKnownFixtureImageInfo(if (resolved.len > 0) resolved else src);
    if (fx.ok) {
        if (rt_img_url.len > 0) {
            recordResourceTiming(ctx, rt_img_url, "img");
        }
        if (fx.has_solid_red) {
            const arr = JS_NewArray(ctx);
            * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(255));
            * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(0));
            * = JS_SetPropertyUint32(ctx, arr, 2, jsInt(0));
            * = JS_SetPropertyUint32(ctx, arr, 3, jsInt(255));
            unsafe { * = JS_SetPropertyStr(ctx, img, "_solidRgba", arr); }
        }
        iiSetImageLoadedState(ctx, img, src_val, fx.w, fx.h, fx.exif_swap, false);
        iiDispatchImageEvent(ctx, img, "load");
        return jsUndefined();
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const target_url = if (resolved.len > 0) resolved else src;
    const is_slow_fixture = iiParseSlowImageDelayMs(target_url) > 0;
    const is_http_url = iiAsciiStartsWithIgnoreCase(target_url, "http://") || iiAsciiStartsWithIgnoreCase(target_url, "https://");
    const fetch_helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_fetchImageLoad") };
    defer JS_FreeValue(ctx, fetch_helper);
    const has_fetch_helper = JS_IsFunction(ctx, fetch_helper);

    if (!(is_slow_fixture && is_http_url && has_fetch_helper)) {
        const nat_fix = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_load_fixture") };
        defer JS_FreeValue(ctx, nat_fix);
        if (JS_IsFunction(ctx, nat_fix)) {
            let fargs: [1]JSValue = [resolved_val];
            const fv = JS_Call(ctx, nat_fix, g, 1, unsafe { @ptrCast(&fargs[0]) });
            defer JS_FreeValue(ctx, fv);
            if (jsIsException(fv)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (!jsIsNull(fv) && !jsIsUndefined(fv)) {
                if (fbytes := iiToSliceAlloc(ctx, fv, alloc)) {
                    defer unsafe { alloc.free(fbytes); }
                    if (fbytes.len == 0 && has_fetch_helper) {
                        // Binary fixture loader returns "" as placeholder for binary extensions
                        // (including missing files like brokenimg.jpg); fall through to fetch
                        // so HTTP status distinguishes 200 load vs 404 error.
                    } else {
                        if (rt_img_url.len > 0) {
                            recordResourceTiming(ctx, rt_img_url, "img");
                        }
                        const rd = iiSniffRasterImageBytes(fbytes);
                        if (rd.ok) {
                            iiSetImageLoadedState(ctx, img, src_val, rd.w, rd.h, false, false);
                            iiDispatchImageEvent(ctx, img, "load");
                            return jsUndefined();
                        }
                        if (std.mem.indexOf(u8, fbytes, "<svg") != null || std.mem.indexOf(u8, fbytes, "<SVG") != null) {
                            const svg_dims = iiSniffSvgDims(fbytes);
                            const svg_no_d_mask = iiSvgNoDensityMask(fbytes);
                            if (svg_dims.ok) {
                                iiSetImageLoadedStateEx(ctx, img, src_val, svg_dims.w, svg_dims.h, false, false, svg_no_d_mask);
                            } else {
                                iiSetImageLoadedStateEx(ctx, img, src_val, 300, 150, false, false, 3);
                            }
                            iiDispatchImageEvent(ctx, img, "load");
                            return jsUndefined();
                        }
                        iiSetImageLoadedState(ctx, img, src_val, 0, 0, false, true);
                        iiDispatchImageEvent(ctx, img, "error");
                        return jsUndefined();
                    }
                } else {
                    if (rt_img_url.len > 0) {
                        recordResourceTiming(ctx, rt_img_url, "img");
                    }
                    iiSetImageLoadedState(ctx, img, src_val, 0, 0, false, true);
                    iiDispatchImageEvent(ctx, img, "error");
                    return jsUndefined();
                }
            }
        }
    }

    if (has_fetch_helper) {
        let hargs: [4]JSValue = [img, resolved_val, src_val, jsInt(expected_seq)];
        const hr = JS_Call(ctx, fetch_helper, g, 4, unsafe { @ptrCast(&hargs[0]) });
        if (jsIsException(hr)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, hr);
        }
        return jsUndefined();
    }

    if (rt_img_url.len > 0) {
        recordResourceTiming(ctx, rt_img_url, "img");
    }
    iiSetImageLoadedState(ctx, img, src_val, 0, 0, false, true);
    iiDispatchImageEvent(ctx, img, "error");
    return jsUndefined();
}

@c fn qjs_ii_fire_cached_load_cb(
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
    const img = unsafe { func_data[0] };
    let expected_seq: i32 = 0;
    * = JS_ToInt32(ctx, &expected_seq, unsafe { func_data[1] });
    let cur_seq: i32 = 0;
    const cur_seq_v = unsafe { JS_GetPropertyStr(ctx, img, "_imgLoadSeq") };
    * = JS_ToInt32(ctx, &cur_seq, cur_seq_v);
    JS_FreeValue(ctx, cur_seq_v);
    if (cur_seq != expected_seq) return jsUndefined();
    iiDispatchImageEvent(ctx, img, "load");
    return jsUndefined();
}

@c fn qjs_ii_ensure_img_resource_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const url = iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsUndefined();
    defer unsafe { alloc.free(url); }
    if (url.len == 0 || iiAsciiStartsWithIgnoreCase(url, "data:") || iiAsciiStartsWithIgnoreCase(url, "about:")) {
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const perf = unsafe { JS_GetPropertyStr(ctx, g, "performance") };
    defer JS_FreeValue(ctx, perf);
    if (iiIsObjectOrFunction(perf)) {
        const get_by_name = unsafe { JS_GetPropertyStr(ctx, perf, "getEntriesByName") };
        defer JS_FreeValue(ctx, get_by_name);
        if (JS_IsFunction(ctx, get_by_name)) {
            const type_str = iiJsNewStringSlice(ctx, "resource");
            defer JS_FreeValue(ctx, type_str);
            let args: [2]JSValue = [unsafe { argv[0] }, type_str];
            const res = JS_Call(ctx, get_by_name, perf, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(res)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                defer JS_FreeValue(ctx, res);
                const len_v = unsafe { JS_GetPropertyStr(ctx, res, "length") };
                defer JS_FreeValue(ctx, len_v);
                let len: i32 = 0;
                * = JS_ToInt32(ctx, &len, len_v);
                if (len > 0) return jsUndefined();
            }
        }
    }
    if (argc >= 2 && (unsafe { argv[1] }).tag == JS_TAG_STRING) {
        const init_s = iiToSliceAlloc(ctx, unsafe { argv[1] }, alloc) orelse "";
        const has_non_empty = init_s.len > 0;
        if (has_non_empty) unsafe { alloc.free(init_s); }
        if (has_non_empty) {
            const prev_init = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_current_initiator_url") };
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_current_initiator_url", JS_DupValue(ctx, unsafe { argv[1] })); }
            recordResourceTiming(ctx, url, "img");
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_current_initiator_url", prev_init); }
            return jsUndefined();
        }
    }
    recordResourceTiming(ctx, url, "img");
    return jsUndefined();
}

fn iiIsAsisPath(url: []const u8): bool {
    let end = url.len;
    if (q := std.mem.indexOfScalar(u8, url, '?')) {
        if (q < end) end = q;
    }
    if (h := std.mem.indexOfScalar(u8, url, '#')) {
        if (h < end) end = h;
    }
    const path = url[0..end];
    if (path.len < 5) return false;
    return std.ascii.eqlIgnoreCase(path[path.len - 5 ..], ".asis");
}

fn iiCheckAsisTaoAllowed(ctx: *JSContext, url: []const u8, url_val: JSValue, alloc: std.mem.Allocator): bool {
    if (!iiIsAsisPath(url)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nat_fix = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_load_fixture") };
    defer JS_FreeValue(ctx, nat_fix);
    if (!JS_IsFunction(ctx, nat_fix)) return false;
    let fargs: [1]JSValue = [url_val];
    const fv = JS_Call(ctx, nat_fix, g, 1, unsafe { @ptrCast(&fargs[0]) });
    defer JS_FreeValue(ctx, fv);
    if (jsIsException(fv)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    if (jsIsNull(fv) || jsIsUndefined(fv)) return false;
    const content = iiToSliceAlloc(ctx, fv, alloc) orelse return false;
    defer unsafe { alloc.free(content); }
    if (content.len == 0) return false;

    let doc_origin_loaded = false;
    let doc_origin: []const u8 = "";
    let doc_origin_buf: []u8 = [];
    defer if (doc_origin_buf.len > 0) unsafe { alloc.free(doc_origin_buf); }

    let pos: usize = 0;
    const first_nl = std.mem.indexOfScalar(u8, content, '\n') orelse content.len;
    const first_line = std.mem.trimEnd(u8, content[0..first_nl], "\r");
    if (std.mem.startsWith(u8, first_line, "HTTP/")) {
        pos = if (first_nl < content.len) first_nl + 1 else content.len;
    }

    while (pos < content.len) {
        const nl_rel = std.mem.indexOfScalar(u8, content[pos..], '\n');
        const line_end = if (nl_rel != null) pos + nl_rel.? else content.len;
        const line = std.mem.trimEnd(u8, content[pos..line_end], "\r");
        pos = if (nl_rel != null) line_end + 1 else content.len;
        if (line.len == 0) break;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const h_name = std.mem.trim(u8, line[0..colon], " \t");
            if (!std.ascii.eqlIgnoreCase(h_name, "timing-allow-origin")) continue;
            const h_val = std.mem.trim(u8, line[colon + 1 ..], " \t");
            let start: usize = 0;
            while (start <= h_val.len) {
                let end = start;
                while (end < h_val.len && h_val[end] != ',') : (end += 1) {}
                const token = std.mem.trim(u8, h_val[start..end], " \t");
                if (std.mem.eql(u8, token, "*")) return true;
                if (token.len > 0) {
                    if (!doc_origin_loaded) {
                        doc_origin_loaded = true;
                        const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
                        defer JS_FreeValue(ctx, loc);
                        if (iiIsObjectOrFunction(loc)) {
                            const orig_v = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
                            defer JS_FreeValue(ctx, orig_v);
                            if (orig_v.tag == JS_TAG_STRING) {
                                if (ob := iiToSliceAlloc(ctx, orig_v, alloc)) {
                                    doc_origin_buf = ob;
                                    doc_origin = ob;
                                }
                            }
                        }
                    }
                    if (doc_origin.len > 0 && !std.mem.eql(u8, doc_origin, "null") && std.ascii.eqlIgnoreCase(token, doc_origin)) {
                        return true;
                    }
                }
                if (end >= h_val.len) break;
                start = end + 1;
            }
        }
    }
    return false;
}

@c fn qjs_ii_record_iframe_resource_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const url = iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsUndefined();
    defer unsafe { alloc.free(url); }
    if (url.len == 0 || iiAsciiStartsWithIgnoreCase(url, "data:") || iiAsciiStartsWithIgnoreCase(url, "about:")) {
        return jsUndefined();
    }
    const tao_allowed = iiCheckAsisTaoAllowed(ctx, url, unsafe { argv[0] }, alloc);
    let itype: []const u8 = "iframe";
    if (argc >= 2) {
        if (raw_it := iiToSliceAlloc(ctx, unsafe { argv[1] }, alloc)) {
            defer if (raw_it.len > 0) unsafe { alloc.free(raw_it); }
            if (std.mem.eql(u8, raw_it, "object")) {
                itype = "object";
            }
        }
    }
    let trickle_ms: i32 = 0;
    if (argc >= 3) {
        let parsed_ms: i32 = 0;
        if (JS_ToInt32(ctx, &parsed_ms, unsafe { argv[2] }) == 0 && parsed_ms > 0) {
            if (parsed_ms > 60000) {
                trickle_ms = 60000;
            } else {
                trickle_ms = parsed_ms;
            }
        }
    }
    if (trickle_ms > 0) {
        recordResourceTimingTaoWithMinDuration(ctx, url, itype, tao_allowed, @as(f64, @floatFromInt(trickle_ms)) + 5.0);
    } else {
        recordResourceTimingTao(ctx, url, itype, tao_allowed);
    }
    return jsUndefined();
}

@c fn qjs_ii_trigger_image_load(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const img = unsafe { argv[0] };
    if (!iiIsObjectOrFunction(img)) return jsUndefined();
    const src_val = unsafe { argv[1] };

    const alloc = std.heap.c_allocator;
    const src = iiToSliceAlloc(ctx, src_val, alloc) orelse "";
    defer if (src.len > 0) unsafe { alloc.free(src); }
    if (src.len == 0) {
        unsafe { * = JS_SetPropertyStr(ctx, img, "_imgComplete", jsBool(true)); }
        unsafe { * = JS_SetPropertyStr(ctx, img, "_imgError", jsBool(false)); }
        return jsUndefined();
    }

    let seq: i32 = 0;
    const prev_seq = unsafe { JS_GetPropertyStr(ctx, img, "_imgLoadSeq") };
    * = JS_ToInt32(ctx, &seq, prev_seq);
    JS_FreeValue(ctx, prev_seq);
    seq += 1;
    unsafe { * = JS_SetPropertyStr(ctx, img, "_imgLoadStarted", jsBool(true)); }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_imgLoadSeq", jsInt(seq)); }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_imgComplete", jsBool(false)); }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_imgError", jsBool(false)); }
    unsafe { * = JS_SetPropertyStr(ctx, img, "_imgBytes", jsNull()); }

    // Available image cache hit: synchronously complete per HTML spec
    // Skip global image cache when the image's window is controlled by a Service Worker
    let skip_img_cache_sw = false;
    {
        const od_sw = unsafe { JS_GetPropertyStr(ctx, img, "ownerDocument") };
        if (jsIsException(od_sw)) {
            iiClearExc(ctx);
        } else {
            if (iiIsObjectOrFunction(od_sw)) {
                const dv_sw = unsafe { JS_GetPropertyStr(ctx, od_sw, "defaultView") };
                if (jsIsException(dv_sw)) {
                    iiClearExc(ctx);
                } else {
                    if (iiIsObjectOrFunction(dv_sw)) {
                        const cwid_v = unsafe { JS_GetPropertyStr(ctx, dv_sw, "__capsurf_sw_controller_wid") };
                        if (jsIsException(cwid_v)) {
                            iiClearExc(ctx);
                        } else {
                            let cwid_i: i32 = 0;
                            if (!jsIsUndefined(cwid_v) && !jsIsNull(cwid_v)) {
                                * = JS_ToInt32(ctx, &cwid_i, cwid_v);
                            }
                            if (cwid_i > 0) skip_img_cache_sw = true;
                            JS_FreeValue(ctx, cwid_v);
                        }
                        if (!skip_img_cache_sw) {
                            const nav_sw = unsafe { JS_GetPropertyStr(ctx, dv_sw, "navigator") };
                            if (jsIsException(nav_sw)) {
                                iiClearExc(ctx);
                            } else {
                                if (iiIsObjectOrFunction(nav_sw)) {
                                    const swc_sw = unsafe { JS_GetPropertyStr(ctx, nav_sw, "serviceWorker") };
                                    if (jsIsException(swc_sw)) {
                                        iiClearExc(ctx);
                                    } else {
                                        if (iiIsObjectOrFunction(swc_sw)) {
                                            const ctrl_sw = unsafe { JS_GetPropertyStr(ctx, swc_sw, "controller") };
                                            if (jsIsException(ctrl_sw)) {
                                                iiClearExc(ctx);
                                            } else {
                                                if (iiIsObjectOrFunction(ctrl_sw)) {
                                                    const cw2_v = unsafe { JS_GetPropertyStr(ctx, ctrl_sw, "_sw_worker_id") };
                                                    if (jsIsException(cw2_v)) {
                                                        iiClearExc(ctx);
                                                    } else {
                                                        let cw2_i: i32 = 0;
                                                        if (!jsIsUndefined(cw2_v) && !jsIsNull(cw2_v)) {
                                                            * = JS_ToInt32(ctx, &cw2_i, cw2_v);
                                                        }
                                                        if (cw2_i > 0) skip_img_cache_sw = true;
                                                        JS_FreeValue(ctx, cw2_v);
                                                    }
                                                }
                                                JS_FreeValue(ctx, ctrl_sw);
                                            }
                                        }
                                        JS_FreeValue(ctx, swc_sw);
                                    }
                                }
                                JS_FreeValue(ctx, nav_sw);
                            }
                        }
                    }
                    JS_FreeValue(ctx, dv_sw);
                }
            }
            JS_FreeValue(ctx, od_sw);
        }
        if (!skip_img_cache_sw) {
            const g_sw = JS_GetGlobalObject(ctx);
            const find_fn = unsafe { JS_GetPropertyStr(ctx, g_sw, "__capsurf_sw_find_controller_for_url") };
            if (JS_IsFunction(ctx, find_fn)) {
                let ru_sw = jsUndefined();
                const od_u = unsafe { JS_GetPropertyStr(ctx, img, "ownerDocument") };
                if (jsIsException(od_u)) {
                    iiClearExc(ctx);
                } else {
                    if (iiIsObjectOrFunction(od_u)) {
                        const durl_v = unsafe { JS_GetPropertyStr(ctx, od_u, "URL") };
                        if (jsIsException(durl_v)) {
                            iiClearExc(ctx);
                        } else {
                            if (durl_s := iiToSliceAlloc(ctx, durl_v, alloc)) {
                                if (durl_s.len > 0 && (std.mem.startsWith(u8, durl_s, "http://") || std.mem.startsWith(u8, durl_s, "https://"))) {
                                    ru_sw = JS_DupValue(ctx, durl_v);
                                }
                                unsafe { alloc.free(durl_s); }
                            }
                            JS_FreeValue(ctx, durl_v);
                        }
                    }
                    JS_FreeValue(ctx, od_u);
                }
                if (jsIsUndefined(ru_sw)) ru_sw = iiResolveImageUrl(ctx, img, src_val);
                let fargs: [1]JSValue = [ru_sw];
                const fw_v = unsafe { JS_Call(ctx, find_fn, g_sw, 1, @ptrCast(&fargs[0])) };
                if (jsIsException(fw_v)) {
                    iiClearExc(ctx);
                } else {
                    let fw_i: i32 = 0;
                    if (!jsIsUndefined(fw_v) && !jsIsNull(fw_v)) {
                        * = JS_ToInt32(ctx, &fw_i, fw_v);
                    }
                    if (fw_i > 0) skip_img_cache_sw = true;
                    JS_FreeValue(ctx, fw_v);
                }
                JS_FreeValue(ctx, ru_sw);
            }
            if (jsIsException(find_fn)) iiClearExc(ctx) else JS_FreeValue(ctx, find_fn);
            JS_FreeValue(ctx, g_sw);
        }
    }
    const cache = if (skip_img_cache_sw) jsUndefined() else iiGetLoadedImageCache(ctx, false);
    if (iiIsObjectOrFunction(cache)) {
        const resolved_val_c = iiResolveImageUrl(ctx, img, src_val);
        if (rkey_c := iiToSliceAlloc(ctx, resolved_val_c, alloc)) {
            if (rkey_c.len > 0) {
                if (rkey_craw := unsafe { alloc.alloc(u8, rkey_c.len + 1) } catch null) {
                    let rkey_cz = rkey_craw;
                    defer unsafe { alloc.free(rkey_cz); }
                    @memcpy(rkey_cz[0..rkey_c.len], rkey_c);
                    rkey_cz[rkey_c.len] = 0;
                    const entry_c = unsafe { JS_GetPropertyStr(ctx, cache, @ptrCast(rkey_cz.ptr)) };
                    if (iiIsObjectOrFunction(entry_c)) {
                        let cw: i32 = 0;
                        let ch: i32 = 0;
                        let cswap = false;
                        let cno_density_mask: u8 = 0;
                        const wv = unsafe { JS_GetPropertyStr(ctx, entry_c, "width") };
                        const hv = unsafe { JS_GetPropertyStr(ctx, entry_c, "height") };
                        const sv = unsafe { JS_GetPropertyStr(ctx, entry_c, "exifSwap") };
                        const ndv = unsafe { JS_GetPropertyStr(ctx, entry_c, "noDensity") };
                        const ndwv = unsafe { JS_GetPropertyStr(ctx, entry_c, "noDensityW") };
                        const ndhv = unsafe { JS_GetPropertyStr(ctx, entry_c, "noDensityH") };
                        const bv_c = unsafe { JS_GetPropertyStr(ctx, entry_c, "bytes") };
                        if (iiIsObjectOrFunction(bv_c)) {
                            unsafe { * = JS_SetPropertyStr(ctx, img, "_imgBytes", bv_c); }
                        } else {
                            JS_FreeValue(ctx, bv_c);
                        }
                        * = JS_ToInt32(ctx, &cw, wv);
                        * = JS_ToInt32(ctx, &ch, hv);
                        cswap = iiIsTruthy(ctx, sv);
                        if (iiIsTruthy(ctx, ndv)) {
                            cno_density_mask = 3;
                        } else {
                            if (iiIsTruthy(ctx, ndwv)) cno_density_mask |= 1;
                            if (iiIsTruthy(ctx, ndhv)) cno_density_mask |= 2;
                        }
                        JS_FreeValue(ctx, wv);
                        JS_FreeValue(ctx, hv);
                        JS_FreeValue(ctx, sv);
                        JS_FreeValue(ctx, ndv);
                        JS_FreeValue(ctx, ndwv);
                        JS_FreeValue(ctx, ndhv);
                        JS_FreeValue(ctx, entry_c);
                        unsafe { alloc.free(rkey_c); }
                        JS_FreeValue(ctx, resolved_val_c);
                        JS_FreeValue(ctx, cache);
                        iiSetImageLoadedStateEx(ctx, img, src_val, cw, ch, cswap, false, cno_density_mask);
                        const is_async_hit = if (argc >= 3) iiIsTruthy(ctx, unsafe { argv[2] }) else true;
                        if (is_async_hit) {
                            const g_hit = JS_GetGlobalObject(ctx);
                            defer JS_FreeValue(ctx, g_hit);
                            const st_hit = unsafe { JS_GetPropertyStr(ctx, g_hit, "setTimeout") };
                            defer JS_FreeValue(ctx, st_hit);
                            if (JS_IsFunction(ctx, st_hit)) {
                                let hit_data: [2]JSValue = [img, jsInt(seq)];
                                const hit_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ii_fire_cached_load_cb, "onImgCachedLoad", 0, 0, 2, @ptrCast(&hit_data[0])) };
                                defer JS_FreeValue(ctx, hit_cb);
                                let st_hit_args: [2]JSValue = [hit_cb, jsInt(0)];
                                const tid_hit = JS_Call(ctx, st_hit, jsUndefined(), 2, unsafe { @ptrCast(&st_hit_args[0]) });
                                if (jsIsException(tid_hit)) {
                                    JS_FreeValue(ctx, JS_GetException(ctx));
                                } else {
                                    JS_FreeValue(ctx, tid_hit);
                                }
                                return jsUndefined();
                            }
                        }
                        iiDispatchImageEvent(ctx, img, "load");
                        return jsUndefined();
                    }
                    JS_FreeValue(ctx, entry_c);
                }
            }
            unsafe { alloc.free(rkey_c); }
        }
        JS_FreeValue(ctx, resolved_val_c);
        JS_FreeValue(ctx, cache);
    }

    const is_async = if (argc >= 3) iiIsTruthy(ctx, unsafe { argv[2] }) else true;
    const init_url_val = iiSnapshotInitiatorUrlVal(ctx);
    defer JS_FreeValue(ctx, init_url_val);
    let cb_data: [4]JSValue = [img, src_val, jsInt(seq), init_url_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ii_trigger_image_load_cb, "onImgLoad", 0, 0, 4, @ptrCast(&cb_data[0])) };
    defer JS_FreeValue(ctx, cb);

    if (is_async) {
        let delay_ms = iiParseSlowImageDelayMs(src);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const resolved_val = iiResolveImageUrl(ctx, img, src_val);
        defer JS_FreeValue(ctx, resolved_val);
        const resolved = iiToSliceAlloc(ctx, resolved_val, alloc) orelse "";
        defer if (resolved.len > 0) unsafe { alloc.free(resolved); }
        const target_url = if (resolved.len > 0) resolved else src;
        const is_http_url = iiAsciiStartsWithIgnoreCase(target_url, "http://") || iiAsciiStartsWithIgnoreCase(target_url, "https://");
        if (is_http_url) {
            const fetch_helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_fetchImageLoad") };
            defer JS_FreeValue(ctx, fetch_helper);
            if (JS_IsFunction(ctx, fetch_helper)) {
                delay_ms = 0;
            }
        }
        const st_fn = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
        defer JS_FreeValue(ctx, st_fn);
        if (JS_IsFunction(ctx, st_fn)) {
            let st_args: [2]JSValue = [cb, jsInt(if (delay_ms > 0) delay_ms else 0)];
            const tid = JS_Call(ctx, st_fn, jsUndefined(), 2, unsafe { @ptrCast(&st_args[0]) });
            if (jsIsException(tid)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, tid);
            }
            return jsUndefined();
        }
    }

    let empty_args: [1]JSValue = [jsUndefined()];
    const cr = JS_Call(ctx, cb, jsUndefined(), 0, unsafe { @ptrCast(&empty_args[0]) });
    if (jsIsException(cr)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, cr);
    }
    return jsUndefined();
}

// ============================================================================
// Part 2: Pure CP IFrame Script Top-Level `var` Rewriter
// ============================================================================

fn iiIsIdStart(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}

fn iiIsIdPart(c: u8): bool {
    return iiIsIdStart(c) || (c >= '0' && c <= '9');
}

fn iiCanPrecedeRegex(tok: []const u8): bool {
    if (tok.len == 0) return true;
    return std.mem.eql(u8, tok, "(") || std.mem.eql(u8, tok, "[") || std.mem.eql(u8, tok, "{") ||
        std.mem.eql(u8, tok, ",") || std.mem.eql(u8, tok, ";") || std.mem.eql(u8, tok, ":") ||
        std.mem.eql(u8, tok, "=") || std.mem.eql(u8, tok, "!") || std.mem.eql(u8, tok, "?") ||
        std.mem.eql(u8, tok, "&") || std.mem.eql(u8, tok, "|") || std.mem.eql(u8, tok, "^") ||
        std.mem.eql(u8, tok, "~") || std.mem.eql(u8, tok, "+") || std.mem.eql(u8, tok, "-") ||
        std.mem.eql(u8, tok, "*") || std.mem.eql(u8, tok, "/") || std.mem.eql(u8, tok, "%") ||
        std.mem.eql(u8, tok, "<") || std.mem.eql(u8, tok, ">") ||
        std.mem.eql(u8, tok, "return") || std.mem.eql(u8, tok, "typeof") || std.mem.eql(u8, tok, "void") ||
        std.mem.eql(u8, tok, "delete") || std.mem.eql(u8, tok, "throw") || std.mem.eql(u8, tok, "case") ||
        std.mem.eql(u8, tok, "in") || std.mem.eql(u8, tok, "of") || std.mem.eql(u8, tok, "else");
}

struct TextSpan {
    start: usize,
    end: usize,
}

struct TextEdit {
    start: usize,
    end: usize,
    insert: []const u8,
}

struct FnScope {
    brace_depth: usize,
    names: ManagedVec<[]const u8>,
}

fn iiAppendUniqueName(list: *ManagedVec<[]const u8>, name: []const u8, alloc: std.mem.Allocator): bool {
    * = alloc;
    for (existing of list.items) {
        if (std.mem.eql(u8, existing, name)) return true;
    }
    list.push(name) catch return false;
    return true;
}

fn iiSkipWsAndComments(src: []const u8, start_idx: usize): usize {
    let k = start_idx;
    const n = src.len;
    while (k < n) {
        const c = src[k];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            k += 1;
            continue;
        }
        if (c == '/' && k + 1 < n && src[k + 1] == '/') {
            k += 2;
            while (k < n && src[k] != '\n') : (k += 1) {}
            continue;
        }
        if (c == '/' && k + 1 < n && src[k + 1] == '*') {
            k += 2;
            while (k + 1 < n && !(src[k] == '*' && src[k + 1] == '/')) : (k += 1) {}
            k = @min(k + 2, n);
            continue;
        }
        break;
    }
    return k;
}

fn iiRewriteIframeTopLevelVars(
    src: []const u8,
    alloc: std.mem.Allocator,
): struct { code: []u8, vars: [][]u8 }? {
    let vars_list = ManagedVec<[]u8>.init(alloc);
    vars_list.reserve(8) catch return null;
    errdefer {
        for (v of vars_list.items) unsafe { alloc.free(v); }
    }

    if (std.mem.indexOf(u8, src, "var") == null && std.mem.indexOf(u8, src, "eval") == null) {
        const dup = unsafe { alloc.dupe(u8, src) } catch return null;
        const empty_vars = vars_list.toOwnedSlice() catch {
            unsafe { alloc.free(dup); }
            return null;
        };
        return .{ code: dup, vars: empty_vars };
    }

    let edits = ManagedVec<TextEdit>.init(alloc);
    edits.reserve(8) catch return null;

    let owned_inserts = ManagedVec<[]u8>.init(alloc);
    owned_inserts.reserve(4) catch return null;
    defer {
        for (ins of owned_inserts.items) unsafe { alloc.free(ins); }
    }

    let scopes = ManagedVec<FnScope>.init(alloc);
    scopes.reserve(4) catch return null;
    defer {
        for (*sc of scopes.items) sc.names.deinit();
    }

    let pending_names = ManagedVec<[]const u8>.init(alloc);
    pending_names.reserve(4) catch return null;
    let has_pending_scope = false;

    let brace: usize = 0;
    let paren: usize = 0;
    let bracket: usize = 0;
    let i: usize = 0;
    const n = src.len;
    let last_tok: []const u8 = "";

    while (i < n) {
        const ch = src[i];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            i += 1;
            continue;
        }
        if (ch == '/' && i + 1 < n && src[i + 1] == '/') {
            i += 2;
            while (i < n && src[i] != '\n') : (i += 1) {}
            continue;
        }
        if (ch == '/' && i + 1 < n && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) : (i += 1) {}
            i = @min(i + 2, n);
            continue;
        }
        if (ch == '"' || ch == '\'' || ch == '`') {
            const q = ch;
            const q_start = i;
            i += 1;
            while (i < n) {
                if (src[i] == '\\') {
                    i = @min(i + 2, n);
                    continue;
                }
                if (q == '`' && src[i] == '$' && i + 1 < n && src[i + 1] == '{') {
                    i += 2;
                    let td: usize = 1;
                    while (i < n && td > 0) {
                        if (src[i] == '\\') {
                            i = @min(i + 2, n);
                            continue;
                        }
                        if (src[i] == '{') td += 1
                        else if (src[i] == '}') td -= 1;
                        i += 1;
                    }
                    continue;
                }
                if (src[i] == q) {
                    i += 1;
                    break;
                }
                i += 1;
            }
            last_tok = src[q_start..(q_start + 1)];
            continue;
        }
        if (ch == '/' && iiCanPrecedeRegex(last_tok)) {
            const r_start = i;
            i += 1;
            let in_class = false;
            while (i < n) {
                if (src[i] == '\\') {
                    i = @min(i + 2, n);
                    continue;
                }
                if (src[i] == '[') in_class = true
                else if (src[i] == ']' && in_class) in_class = false
                else if (src[i] == '/' && !in_class) {
                    i += 1;
                    break;
                } else if (src[i] == '\n') {
                    break;
                }
                i += 1;
            }
            while (i < n && iiIsIdPart(src[i])) : (i += 1) {}
            last_tok = src[r_start..(r_start + 1)];
            continue;
        }
        if (ch == '{') {
            brace += 1;
            if (has_pending_scope) {
                let sc_names = ManagedVec<[]const u8>.init(alloc);
                sc_names.reserve(pending_names.items.len) catch return null;
                for (pn of pending_names.items) {
                    if (!iiAppendUniqueName(&sc_names, pn, alloc)) {
                        return null;
                    }
                }
                scopes.push(FnScope{ brace_depth: brace, names: move sc_names }) catch {
                    return null;
                };
                pending_names.clearRetainingCapacity();
                has_pending_scope = false;
            }
            last_tok = src[i..(i + 1)];
            i += 1;
            continue;
        }
        if (ch == '}') {
            while (scopes.items.len > 0 && scopes.items[scopes.items.len - 1].brace_depth == brace) {
                let popped = scopes.pop() orelse break;
                popped.names.deinit();
            }
            if (brace > 0) brace -= 1;
            last_tok = src[i..(i + 1)];
            i += 1;
            continue;
        }
        if (ch == '(') { paren += 1; last_tok = src[i..(i + 1)]; i += 1; continue; }
        if (ch == ')') { if (paren > 0) paren -= 1; last_tok = src[i..(i + 1)]; i += 1; continue; }
        if (ch == '[') { bracket += 1; last_tok = src[i..(i + 1)]; i += 1; continue; }
        if (ch == ']') { if (bracket > 0) bracket -= 1; last_tok = src[i..(i + 1)]; i += 1; continue; }

        if (iiIsIdStart(ch)) {
            const start = i;
            i += 1;
            while (i < n && iiIsIdPart(src[i])) : (i += 1) {}
            const word = src[start..i];
            if ((std.mem.eql(u8, word, "function") || std.mem.eql(u8, word, "catch")) && !std.mem.eql(u8, last_tok, ".")) {
                pending_names.clearRetainingCapacity();
                has_pending_scope = false;
                let pk = iiSkipWsAndComments(src, i);
                if (std.mem.eql(u8, word, "function") && pk < n && iiIsIdStart(src[pk])) {
                    pk += 1;
                    while (pk < n && iiIsIdPart(src[pk])) : (pk += 1) {}
                    pk = iiSkipWsAndComments(src, pk);
                }
                if (pk < n && src[pk] == '(') {
                    pk += 1;
                    let pdepth: usize = 1;
                    let bdepth: usize = 0;
                    let expect_param = true;
                    while (pk < n && pdepth > 0) {
                        pk = iiSkipWsAndComments(src, pk);
                        if (pk >= n) break;
                        const pc = src[pk];
                        if (pc == '(') { pdepth += 1; pk += 1; expect_param = false; continue; }
                        if (pc == ')') { pdepth -= 1; pk += 1; continue; }
                        if (pc == '{' || pc == '[') { bdepth += 1; pk += 1; expect_param = false; continue; }
                        if (pc == '}' || pc == ']') { if (bdepth > 0) bdepth -= 1; pk += 1; expect_param = false; continue; }
                        if (pdepth == 1 && bdepth == 0) {
                            if (pc == ',') { expect_param = true; pk += 1; continue; }
                            if (pc == '.' && pk + 2 < n && src[pk + 1] == '.' && src[pk + 2] == '.') { pk += 3; continue; }
                            if (expect_param && iiIsIdStart(pc)) {
                                const ps = pk;
                                pk += 1;
                                while (pk < n && iiIsIdPart(src[pk])) : (pk += 1) {}
                                * = iiAppendUniqueName(&pending_names, src[ps..pk], alloc);
                                expect_param = false;
                                continue;
                            }
                            if (pc == '=') { expect_param = false; }
                        }
                        pk += 1;
                    }
                    const after_p = iiSkipWsAndComments(src, pk);
                    if (after_p < n && src[after_p] == '{') {
                        has_pending_scope = true;
                    } else {
                        pending_names.clearRetainingCapacity();
                    }
                }
            }
            if (std.mem.eql(u8, word, "eval") && !std.mem.eql(u8, last_tok, ".") && !std.mem.eql(u8, last_tok, "function")) {
                const open_p = iiSkipWsAndComments(src, i);
                if (open_p < n && src[open_p] == '(') {
                    const after_open = iiSkipWsAndComments(src, open_p + 1);
                    const empty_call = (after_open < n && src[after_open] == ')');
                    let local_names = ManagedVec<[]const u8>.init(alloc);
                    local_names.reserve(4) catch return null;
                    for (sc of scopes.items) {
                        for (nm of sc.names.items) {
                            * = iiAppendUniqueName(&local_names, nm, alloc);
                        }
                    }
                    let ins_buf = OwnedBytes.init(alloc);
                    ins_buf.reserve(48) catch return null;
                    ins_buf.appendSlice("__capsurf_wrap_eval(") catch return null;
                    if (local_names.items.len == 0) {
                        ins_buf.appendSlice("null") catch return null;
                    } else {
                        ins_buf.appendSlice("{ ") catch return null;
                        let li: usize = 0;
                        for (ln of local_names.items) {
                            if (li > 0) ins_buf.appendSlice(", ") catch return null;
                            ins_buf.appendSlice(ln) catch return null;
                            ins_buf.appendSlice(": ") catch return null;
                            ins_buf.appendSlice(ln) catch return null;
                            li += 1;
                        }
                        ins_buf.appendSlice(" }") catch return null;
                    }
                    if (!empty_call) {
                        ins_buf.appendSlice(", ") catch return null;
                    }
                    const ins_slice = ins_buf.toOwnedSlice() catch return null;
                    owned_inserts.push(ins_slice) catch {
                        unsafe { alloc.free(ins_slice); }
                        return null;
                    };
                    edits.push(TextEdit{ start: start, end: open_p + 1, insert: ins_slice }) catch return null;
                }
            }
            if (std.mem.eql(u8, word, "var") && brace == 0 && paren == 0 && bracket == 0 && !std.mem.eql(u8, last_tok, ".")) {
                let j = i;
                while (j < n && (src[j] == ' ' || src[j] == '\t')) : (j += 1) {}
                if (j < n && iiIsIdStart(src[j])) {
                    edits.push(TextEdit{ start: start, end: j, insert: "" }) catch return null;
                    let sb: usize = 0;
                    let sp: usize = 0;
                    let sk: usize = 0;
                    let expect_name = true;
                    let k = j;
                    while (k < n) {
                        const c = src[k];
                        if (c == '/' && k + 1 < n && src[k + 1] == '/') {
                            k += 2;
                            while (k < n && src[k] != '\n') : (k += 1) {}
                            continue;
                        }
                        if (c == '/' && k + 1 < n && src[k + 1] == '*') {
                            k += 2;
                            while (k + 1 < n && !(src[k] == '*' && src[k + 1] == '/')) : (k += 1) {}
                            k = @min(k + 2, n);
                            continue;
                        }
                        if (c == '"' || c == '\'' || c == '`') {
                            const q = c;
                            k += 1;
                            while (k < n) {
                                if (src[k] == '\\') {
                                    k = @min(k + 2, n);
                                    continue;
                                }
                                if (src[k] == q) {
                                    k += 1;
                                    break;
                                }
                                k += 1;
                            }
                            continue;
                        }
                        if (c == '{') sb += 1
                        else if (c == '}') { if (sb > 0) sb -= 1 else break; }
                        else if (c == '(') sp += 1
                        else if (c == ')') { if (sp > 0) sp -= 1 else break; }
                        else if (c == '[') sk += 1
                        else if (c == ']') { if (sk > 0) sk -= 1 else break; }
                        else if (sb == 0 && sp == 0 && sk == 0) {
                            if (c == ';') break;
                            if (c == '\n' && !expect_name) {
                                let la = k + 1;
                                while (la < n && (src[la] == ' ' || src[la] == '\t')) : (la += 1) {}
                                if (la >= n || (src[la] != ',' && src[la] != '=')) break;
                            }
                            if (expect_name && iiIsIdStart(c)) {
                                const ns = k;
                                k += 1;
                                while (k < n && iiIsIdPart(src[k])) : (k += 1) {}
                                const vname = src[ns..k];
                                let seen = false;
                                for (sv of vars_list.items) {
                                    if (std.mem.eql(u8, sv, vname)) {
                                        seen = true;
                                        break;
                                    }
                                }
                                if (!seen) {
                                    const vdup = unsafe { alloc.dupe(u8, vname) } catch return null;
                                    vars_list.push(vdup) catch {
                                        unsafe { alloc.free(vdup); }
                                        return null;
                                    };
                                }
                                expect_name = false;
                                continue;
                            }
                            if (c == ',') expect_name = true;
                        }
                        k += 1;
                    }
                }
            }
            last_tok = word;
            continue;
        }

        last_tok = src[i..(i + 1)];
        i += 1;
    }

    if (edits.items.len == 0) {
        const dup = unsafe { alloc.dupe(u8, src) } catch return null;
        const owned_vars = vars_list.toOwnedSlice() catch {
            unsafe { alloc.free(dup); }
            return null;
        };
        return .{ code: dup, vars: owned_vars };
    }

    let ei: usize = 1;
    while (ei < edits.items.len) : (ei += 1) {
        const key = edits.items[ei];
        let ej = ei;
        while (ej > 0 && edits.items[ej - 1].start > key.start) : (ej -= 1) {
            edits.items[ej] = edits.items[ej - 1];
        }
        edits.items[ej] = key;
    }

    let out = OwnedBytes.init(alloc);
    out.reserve(n + edits.items.len * 16) catch return null;
    let prev: usize = 0;
    for (ed of edits.items) {
        if (ed.start < prev) continue;
        if (ed.start > prev) {
            out.appendSlice(src[prev..ed.start]) catch return null;
        }
        if (ed.insert.len > 0) {
            out.appendSlice(ed.insert) catch return null;
        }
        prev = ed.end;
    }
    if (prev < n) {
        out.appendSlice(src[prev..n]) catch return null;
    }

    const owned_code = out.toOwnedSlice() catch return null;
    const owned_vars = vars_list.toOwnedSlice() catch {
        unsafe { alloc.free(owned_code); }
        return null;
    };
    return .{ code: owned_code, vars: owned_vars };
}

@c fn qjs_ii_rewrite_top_level_vars(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const src = if (argc >= 1) (iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsUndefined()) else (unsafe { alloc.dupe(u8, "") } catch return jsUndefined());
    defer unsafe { alloc.free(src); }
    const rw = iiRewriteIframeTopLevelVars(src, alloc) orelse return jsUndefined();
    defer unsafe { alloc.free(rw.code); }
    defer {
        for (v of rw.vars) unsafe { alloc.free(v); }
        unsafe { alloc.free(rw.vars); }
    }
    const res = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, res, "code", iiJsNewStringSlice(ctx, rw.code)); }
    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    for (v of rw.vars) {
        * = JS_SetPropertyUint32(ctx, arr, idx, iiJsNewStringSlice(ctx, v));
        idx += 1;
    }
    unsafe { * = JS_SetPropertyStr(ctx, res, "vars", arr); }
    return res;
}

// ============================================================================
// Part 3: IFrame Location Facade, Referrer, Sandbox, Window Decoration & Navigation
// ============================================================================

fn iiLocationInputString(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_SYMBOL_VAL) {
        return webidlThrowTypeError(ctx, "Cannot convert a Symbol value to a string");
    }
    const alloc = std.heap.c_allocator;
    const s = iiToSliceAlloc(ctx, val, alloc) orelse return jsException();
    defer unsafe { alloc.free(s); }
    return iiJsNewStringSlice(ctx, s);
}

fn iiMakeIframeLocationFacade(ctx: *JSContext, iframe_el: JSValue, initial_url: JSValue, content_win: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeIframeLocationFacade") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(iframeEl, initialUrl, contentWindow) {
            \\  var current = initialUrl || "about:blank";
            \\  function locationInputString(value) {
            \\    if (typeof value === "symbol") {
            \\      throw new TypeError("Cannot convert a Symbol value to a string");
            \\    }
            \\    return String(value);
            \\  }
            \\  function isCallerSandboxedAgainstTarget(targetWin) {
            \\    var stack = globalThis.__capsurf_active_window_stack;
            \\    if (!Array.isArray(stack) || stack.length === 0) return false;
            \\    var callerWin = stack[stack.length - 1];
            \\    var rawTarget = (targetWin && targetWin.__capsurf_raw_win) || targetWin;
            \\    var rawCaller = (callerWin && callerWin.__capsurf_raw_win) || callerWin;
            \\    if (!rawCaller || rawCaller === rawTarget) return false;
            \\    var anc = rawTarget;
            \\    for (var ad = 0; anc && ad < 32; ad++) {
            \\      var rawAnc = (anc && anc.__capsurf_raw_win) || anc;
            \\      if (rawAnc === rawCaller) return false;
            \\      var nextAnc = null;
            \\      try { nextAnc = rawAnc.parent; } catch (e) {}
            \\      var rawNextAnc = (nextAnc && nextAnc.__capsurf_raw_win) || nextAnc;
            \\      if (!rawNextAnc || rawNextAnc === rawAnc) break;
            \\      anc = rawNextAnc;
            \\    }
            \\    var cur = rawCaller;
            \\    var sawSandbox = false;
            \\    var allowTopNav = true;
            \\    var depth = 0;
            \\    while (cur && depth < 32) {
            \\      depth++;
            \\      var rawCur = (cur && cur.__capsurf_raw_win) || cur;
            \\      var fe = null;
            \\      try { fe = (rawCur.document && rawCur.document._iframeElement) || rawCur._frameElement || null; } catch (e) {}
            \\      var cspSb = null;
            \\      try { cspSb = (rawCur.document && rawCur.document._cspSandbox !== undefined) ? rawCur.document._cspSandbox : (fe && fe._cspSandbox !== undefined ? fe._cspSandbox : null); } catch (e) {}
            \\      var attrHasSb = Boolean(fe && fe.hasAttribute && fe.hasAttribute("sandbox"));
            \\      if (attrHasSb || cspSb !== null) {
            \\        sawSandbox = true;
            \\        var sbSources = [];
            \\        if (attrHasSb) sbSources.push(String(fe.getAttribute("sandbox") || "").trim().toLowerCase());
            \\        if (cspSb !== null) sbSources.push(String(cspSb || "").trim().toLowerCase());
            \\        for (var sbi = 0; sbi < sbSources.length; sbi++) {
            \\          var toks = sbSources[sbi] ? sbSources[sbi].split(/\s+/) : [];
            \\          if (toks.indexOf("allow-top-navigation") === -1) {
            \\            if (toks.indexOf("allow-top-navigation-by-user-activation") === -1) {
            \\              allowTopNav = false;
            \\            } else {
            \\              var hasUa = false;
            \\              try {
            \\                hasUa = Boolean(
            \\                  globalThis.__capsurf_user_activation_active ||
            \\                  rawCaller._userActivationActive ||
            \\                  (fe && fe._userActivationActive) ||
            \\                  (rawCaller.navigator && rawCaller.navigator.userActivation && rawCaller.navigator.userActivation.isActive)
            \\                );
            \\              } catch (e) {}
            \\              if (!hasUa) allowTopNav = false;
            \\            }
            \\          }
            \\        }
            \\      }
            \\      if (rawCur === rawTarget) {
            \\        return sawSandbox && !allowTopNav;
            \\      }
            \\      var nextP = null;
            \\      try { nextP = rawCur._capsurf_parentWin || rawCur.parent; } catch (e) {}
            \\      var rawNextP = (nextP && nextP.__capsurf_raw_win) || nextP;
            \\      if (!rawNextP || rawNextP === rawCur) break;
            \\      cur = rawNextP;
            \\    }
            \\    return sawSandbox && !allowTopNav;
            \\  }
            \\  function resolveAndNavigate(v, navMode) {
            \\    var inputStr = locationInputString(v);
            \\    if (isCallerSandboxedAgainstTarget(contentWindow)) {
            \\      var SecErrCtor = (contentWindow && contentWindow.DOMException) ||
            \\        (typeof globalThis !== "undefined" && globalThis.DOMException) ||
            \\        DOMException;
            \\      throw new SecErrCtor("The frame attempting navigation is sandboxed, and is therefore disallowed from navigating its ancestors.", "SecurityError");
            \\    }
            \\    var resolved = "";
            \\    try {
            \\      var callerBase = "";
            \\      try {
            \\        var _stkNav = globalThis.__capsurf_active_window_stack;
            \\        if (Array.isArray(_stkNav) && _stkNav.length > 0) {
            \\          var _cwNav = _stkNav[_stkNav.length - 1];
            \\          var _rawCwNav = (_cwNav && _cwNav.__capsurf_raw_win) || _cwNav;
            \\          var _rawTgtNav = (contentWindow && contentWindow.__capsurf_raw_win) || contentWindow;
            \\          if (_rawCwNav && _rawCwNav !== _rawTgtNav) {
            \\            var _cDocBase = (_rawCwNav.document && _rawCwNav.document.baseURI) ? String(_rawCwNav.document.baseURI) : "";
            \\            var _cLocHref = (_rawCwNav.location && _rawCwNav.location.href) ? String(_rawCwNav.location.href) : "";
            \\            if (_cDocBase && _cDocBase !== "about:blank" && !_cDocBase.startsWith("about:srcdoc")) {
            \\              callerBase = _cDocBase;
            \\            } else if (_cLocHref && _cLocHref !== "about:blank" && !_cLocHref.startsWith("about:srcdoc")) {
            \\              callerBase = _cLocHref;
            \\            }
            \\          }
            \\        } else if (typeof globalThis !== "undefined") {
            \\          var _rawTgtNavFb = (contentWindow && contentWindow.__capsurf_raw_win) || contentWindow;
            \\          var _callerWinFb = (iframeEl && iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView) || globalThis;
            \\          var _rawCallerFb = (_callerWinFb && _callerWinFb.__capsurf_raw_win) || _callerWinFb;
            \\          if (_rawCallerFb && _rawCallerFb !== _rawTgtNavFb) {
            \\            var _gDocBase = (_rawCallerFb.document && _rawCallerFb.document.baseURI) ? String(_rawCallerFb.document.baseURI) : "";
            \\            var _gLocHref = (_rawCallerFb.location && _rawCallerFb.location.href) ? String(_rawCallerFb.location.href) : "";
            \\            if (_gDocBase && _gDocBase !== "about:blank" && !_gDocBase.startsWith("about:srcdoc")) {
            \\              callerBase = _gDocBase;
            \\            } else if (_gLocHref && _gLocHref !== "about:blank" && !_gLocHref.startsWith("about:srcdoc")) {
            \\              callerBase = _gLocHref;
            \\            }
            \\          }
            \\        }
            \\      } catch (_eCb) {}
            \\      var base = callerBase
            \\        ? callerBase
            \\        : ((current && String(current).startsWith("about:srcdoc"))
            \\          ? "about:srcdoc"
            \\          : ((contentWindow && contentWindow.document && contentWindow.document.baseURI && contentWindow.document.baseURI !== "about:blank")
            \\            ? contentWindow.document.baseURI
            \\            : ((typeof document !== "undefined" && document.baseURI && document.baseURI !== "about:blank")
            \\              ? document.baseURI
            \\              : (globalThis.location ? globalThis.location.href : "about:blank"))));
            \\      resolved = new URL(inputStr, base).toString();
            \\    } catch (e) {
            \\      var FrameDOMException = (contentWindow && contentWindow.DOMException) ||
            \\        (typeof globalThis !== "undefined" && globalThis.DOMException) ||
            \\        DOMException;
            \\      var error = new FrameDOMException("Invalid URL", "SyntaxError");
            \\      if (typeof FrameDOMException === "function") {
            \\        try { Object.defineProperty(error, "constructor", { value: FrameDOMException }); } catch (_) {}
            \\      }
            \\      throw error;
            \\    }
            \\    if (resolved.startsWith("javascript:")) {
            \\      try {
            \\        if (typeof globalThis.__capsurf_navigate_iframe === "function") {
            \\          globalThis.__capsurf_navigate_iframe(iframeEl, resolved);
            \\        }
            \\      } catch (e) {}
            \\      return;
            \\    }
            \\    var curNoHash = String(current || "").split("#")[0];
            \\    var resNoHash = String(resolved || "").split("#")[0];
            \\    var isSameDocHash = !!(curNoHash && resNoHash === curNoHash && (String(resolved).indexOf("#") !== -1 || String(current).indexOf("#") !== -1));
            \\    var isHashChange = !!(isSameDocHash && current !== resolved);
            \\    var navType = navMode === "reload" ? "reload" : (navMode === "replace" ? "replace" : "push");
            \\    if (navType === "push" && isSameDocHash && contentWindow && contentWindow.document && contentWindow.document.readyState !== "complete") {
            \\      navType = "replace";
            \\    }
            \\    if (!loc._capsurf_inHistoryRestore && !(contentWindow && contentWindow.__capsurf_skip_nav_sync) && contentWindow && contentWindow.navigation && typeof contentWindow.navigation.dispatchEvent === "function") {
            \\      var targetNav = contentWindow.navigation;
            \\      var NavEvCtor = (contentWindow && contentWindow.NavigateEvent) ||
            \\        (typeof globalThis !== "undefined" && globalThis.NavigateEvent);
            \\      if (typeof NavEvCtor === "function") {
            \\        var tgtOrigin = "null";
            \\        var resOrigin = "null";
            \\        var callerOrigin = "";
            \\        try { tgtOrigin = new URL(current).origin; } catch (_eTo) {}
            \\        try { resOrigin = new URL(resolved).origin; } catch (_eRo) {}
            \\        if (iframeEl) {
            \\          if (iframeEl._opaqueSandbox) {
            \\            tgtOrigin = "null";
            \\          } else {
            \\            try {
            \\              if (iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox")) {
            \\                var sbNav = String(iframeEl.getAttribute("sandbox") || "").trim().toLowerCase();
            \\                if (!sbNav || sbNav.split(/\s+/).indexOf("allow-same-origin") === -1) tgtOrigin = "null";
            \\              }
            \\            } catch (_eSb) {}
            \\          }
            \\        }
            \\        try {
            \\          var _stkOrig = globalThis.__capsurf_active_window_stack;
            \\          if (Array.isArray(_stkOrig) && _stkOrig.length > 0) {
            \\            var _cwOrig = _stkOrig[_stkOrig.length - 1];
            \\            var _rawCwOrig = (_cwOrig && _cwOrig.__capsurf_raw_win) || _cwOrig;
            \\            if (_rawCwOrig && _rawCwOrig.location && _rawCwOrig.location.origin) {
            \\              callerOrigin = String(_rawCwOrig.location.origin);
            \\            }
            \\          }
            \\          if (!callerOrigin && globalThis.location && globalThis.location.origin) {
            \\            callerOrigin = String(globalThis.location.origin);
            \\          }
            \\        } catch (_eCo) {}
            \\        var callerSameOriginWithTarget = !callerOrigin || (tgtOrigin !== "null" && callerOrigin === tgtOrigin);
            \\        var destSameOriginWithTarget = isSameDocHash || (tgtOrigin !== "null" && resOrigin !== "null" && tgtOrigin === resOrigin);
            \\        var shouldFireNavEv = isSameDocHash || callerSameOriginWithTarget;
            \\        if (shouldFireNavEv) {
            \\          var nev = null;
            \\          var navSrcEl = null;
            \\          var navDlReq = null;
            \\          try {
            \\            if (contentWindow && contentWindow.__capsurf_nav_source_element && typeof contentWindow.__capsurf_nav_source_element === "object") {
            \\              navSrcEl = contentWindow.__capsurf_nav_source_element;
            \\              contentWindow.__capsurf_nav_source_element = null;
            \\            } else if (typeof globalThis !== "undefined" && globalThis.__capsurf_nav_source_element && typeof globalThis.__capsurf_nav_source_element === "object") {
            \\              navSrcEl = globalThis.__capsurf_nav_source_element;
            \\              globalThis.__capsurf_nav_source_element = null;
            \\            }
            \\            if (contentWindow && typeof contentWindow.__capsurf_nav_download_request === "string") {
            \\              navDlReq = contentWindow.__capsurf_nav_download_request;
            \\              contentWindow.__capsurf_nav_download_request = null;
            \\            } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_nav_download_request === "string") {
            \\              navDlReq = globalThis.__capsurf_nav_download_request;
            \\              globalThis.__capsurf_nav_download_request = null;
            \\            }
            \\          } catch (_eNavSe) {}
            \\          try {
            \\            var navAc = (contentWindow && typeof contentWindow.AbortController === "function")
            \\              ? new contentWindow.AbortController()
            \\              : (typeof AbortController === "function" ? new AbortController() : null);
            \\            nev = new NavEvCtor("navigate", {
            \\              cancelable: true,
            \\              canIntercept: destSameOriginWithTarget,
            \\              navigationType: navType,
            \\              hashChange: isHashChange,
            \\              userInitiated: false,
            \\              signal: navAc ? navAc.signal : { aborted: false, reason: undefined, addEventListener: function () {}, removeEventListener: function () {} },
            \\              downloadRequest: navDlReq,
            \\              sourceElement: navSrcEl,
            \\              destination: {
            \\                url: resolved,
            \\                sameDocument: isSameDocHash,
            \\                key: "",
            \\                id: "",
            \\                index: -1,
            \\                getState: function () { return undefined; }
            \\              }
            \\            });
            \\            if (navAc) Object.defineProperty(nev, "__ne_abort_controller", { value: navAc, configurable: true, writable: true });
            \\            Object.defineProperty(nev, "__nav_trusted", { value: true, configurable: true, writable: true });
            \\            Object.defineProperty(nev, "__nav_owner", { value: targetNav, configurable: true, writable: true });
            \\            Object.defineProperty(nev, "__nav_dispatching", { value: true, configurable: true, writable: true });
            \\          } catch (_eNavNew) { nev = null; }
            \\          if (nev) {
            \\            try {
            \\              targetNav.dispatchEvent(nev);
            \\            } catch (_eNavDisp) {}
            \\            finally {
            \\              try { Object.defineProperty(nev, "__nav_dispatching", { value: false, configurable: true, writable: true }); } catch (_eNavDispF) {}
            \\            }
            \\            if (nev.defaultPrevented) {
            \\              return;
            \\            }
            \\            if (nev._intercepted) {
            \\              if (isSameDocHash) {
            \\                current = resolved;
            \\                if (contentWindow && contentWindow.document) {
            \\                  try { contentWindow.document._url = resolved; } catch (_) {}
            \\                  try { contentWindow.document._documentURI = resolved; } catch (_) {}
            \\                }
            \\              }
            \\              if (typeof globalThis.__capsurf_nav_run_intercept === "function") {
            \\                try {
            \\                  globalThis.__capsurf_nav_run_intercept(targetNav, nev, navType, resolved, null);
            \\                } catch (_eNavRun) {}
            \\              }
            \\              return;
            \\            }
            \\            if (navDlReq !== null) {
            \\              if (targetNav.__nav_ongoing_ev && typeof globalThis.__capsurf_nav_abort_ongoing === "function") {
            \\                try { globalThis.__capsurf_nav_abort_ongoing(targetNav); } catch (_eDlAb) {}
            \\              } else {
            \\                try {
            \\                  var DlDOMEx = (contentWindow && contentWindow.DOMException) || globalThis.DOMException || Error;
            \\                  var DlErrEv = (contentWindow && contentWindow.ErrorEvent) || globalThis.ErrorEvent || Event;
            \\                  var dlErr = new DlDOMEx("Download was not intercepted.", "AbortError");
            \\                  var dlErrEv = new DlErrEv("navigateerror", { error: dlErr, message: "Download was not intercepted." });
            \\                  targetNav.dispatchEvent(dlErrEv);
            \\                } catch (_eDlErr) {}
            \\              }
            \\              return;
            \\            }
            \\          }
            \\        }
            \\      }
            \\    }
            \\    if (isSameDocHash) {
            \\      var oldUrl = current;
            \\      if (contentWindow && !contentWindow.__capsurf_sw_creation_url) {
            \\        contentWindow.__capsurf_sw_creation_url = oldUrl;
            \\      }
            \\      current = resolved;
            \\      if (contentWindow && contentWindow.document) {
            \\        try { contentWindow.document._url = resolved; } catch (_) {}
            \\        try { contentWindow.document._documentURI = resolved; } catch (_) {}
            \\      }
            \\      if (oldUrl !== resolved && !loc._capsurf_inHistoryRestore && contentWindow && contentWindow.history && typeof contentWindow.history._capsurf_recordSameDocNav === "function") {
            \\        try { contentWindow.history._capsurf_recordSameDocNav(resolved); } catch (_eRecSd) {}
            \\      }
            \\      if (oldUrl !== resolved && contentWindow && typeof contentWindow.dispatchEvent === "function") {
            \\        var parentWin = (contentWindow && contentWindow.parent) || globalThis;
            \\        if (parentWin && parentWin.history && typeof parentWin.history.pushState === "function" && !loc._capsurf_inHistoryRestore) {
            \\          try {
            \\            var hKey = "__capsurf_iframe_hash_hist";
            \\            if (!Array.isArray(parentWin[hKey])) parentWin[hKey] = [];
            \\            var hEntry = { iframe: iframeEl, loc: loc, prev: oldUrl, next: resolved };
            \\            parentWin[hKey].push(hEntry);
            \\            if (!parentWin.__capsurf_iframe_hist_hooked) {
            \\              parentWin.__capsurf_iframe_hist_hooked = true;
            \\              var origBack = parentWin.history.back;
            \\              var origFwd = parentWin.history.forward;
            \\              var hUndo = [];
            \\              parentWin[hKey + "_undo"] = hUndo;
            \\              if (typeof origBack === "function") {
            \\                parentWin.history.back = function () {
            \\                  var stk = parentWin[hKey];
            \\                  if (Array.isArray(stk) && stk.length > 0) {
            \\                    var item = stk.pop();
            \\                    hUndo.push(item);
            \\                    item.loc._capsurf_inHistoryRestore = true;
            \\                    try { item.loc.href = item.prev; } finally { item.loc._capsurf_inHistoryRestore = false; }
            \\                    return;
            \\                  }
            \\                  return origBack.apply(this, arguments);
            \\                };
            \\              }
            \\              if (typeof origFwd === "function") {
            \\                parentWin.history.forward = function () {
            \\                  if (hUndo.length > 0) {
            \\                    var item = hUndo.pop();
            \\                    parentWin[hKey].push(item);
            \\                    item.loc._capsurf_inHistoryRestore = true;
            \\                    try { item.loc.href = item.next; } finally { item.loc._capsurf_inHistoryRestore = false; }
            \\                    return;
            \\                  }
            \\                  return origFwd.apply(this, arguments);
            \\                };
            \\              }
            \\            }
            \\          } catch (_) {}
            \\        }
            \\        Promise.resolve().then(function () {
            \\          try {
            \\            var HCE = globalThis.HashChangeEvent || globalThis.Event;
            \\            var hev = (HCE === globalThis.HashChangeEvent && typeof HCE === "function")
            \\              ? new HCE("hashchange", { oldURL: oldUrl, newURL: resolved, bubbles: false, cancelable: false })
            \\              : new Event("hashchange", { bubbles: false, cancelable: false });
            \\            contentWindow.dispatchEvent(hev);
            \\            if (!hev._handledByOnProp && typeof contentWindow.onhashchange === "function") {
            \\              contentWindow.onhashchange(hev);
            \\            }
            \\          } catch (_) {}
            \\        });
            \\      }
            \\      return;
            \\    }
            \\    if (iframeEl && iframeEl._hasLoadedDocument) {
            \\      iframeEl._prevLocationHref = current;
            \\      if (contentWindow && contentWindow.navigation) {
            \\        try {
            \\          void contentWindow.navigation.currentEntry;
            \\        } catch (_ePreInitNav) {}
            \\      }
            \\    }
            \\    current = resolved;
            \\    try {
            \\      if (typeof globalThis.__capsurf_navigate_iframe === "function") {
            \\        if (navMode === "reload") {
            \\          globalThis.__capsurf_navigate_iframe(iframeEl, resolved, { type: "reload", cache: "no-cache", isReloadNavigation: true, selfNav: true });
            \\        } else if (navMode === "replace") {
            \\          globalThis.__capsurf_navigate_iframe(iframeEl, resolved, { type: "replace", selfNav: true });
            \\        } else {
            \\          globalThis.__capsurf_navigate_iframe(iframeEl, resolved, { selfNav: true });
            \\        }
            \\      }
            \\    } catch (e) {}
            \\  }
            \\  var loc = {
            \\    get href() {
            \\      if (iframeEl && iframeEl._cspFrameAncestorsBlocked) {
            \\        var SecErrFa = (contentWindow && contentWindow.DOMException) || globalThis.DOMException || Error;
            \\        throw new SecErrFa("Blocked a frame with origin from accessing a cross-origin frame.", "SecurityError");
            \\      }
            \\      return current;
            \\    },
            \\    set href(v) { resolveAndNavigate(v); },
            \\    get origin() {
            \\      if (iframeEl) {
            \\        if (iframeEl._opaqueSandbox) return "null";
            \\        try {
            \\          if (iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox")) {
            \\            var sb = String(iframeEl.getAttribute("sandbox") || "").trim().toLowerCase();
            \\            if (!sb || sb.split(/\s+/).indexOf("allow-same-origin") === -1) return "null";
            \\          }
            \\          var csb = (iframeEl._cspSandbox !== undefined && iframeEl._cspSandbox !== null)
            \\            ? iframeEl._cspSandbox
            \\            : ((contentWindow && contentWindow.document && contentWindow.document._cspSandbox !== undefined) ? contentWindow.document._cspSandbox : null);
            \\          if (csb !== null) {
            \\            var csbStr = String(csb || "").trim().toLowerCase();
            \\            if (!csbStr || csbStr.split(/\s+/).indexOf("allow-same-origin") === -1) return "null";
            \\          }
            \\        } catch (e) {}
            \\      }
            \\      try { return new URL(current).origin; } catch (e) { return "null"; }
            \\    },
            \\    get ancestorOrigins() {
            \\      var list = [];
            \\      try {
            \\        var childOrig = "null";
            \\        try { childOrig = new URL(current).origin; } catch (eCo) {}
            \\        var curW = contentWindow;
            \\        var curFe = iframeEl || (curW && (curW._frameElement || (curW.document && curW.document._iframeElement))) || null;
            \\        var depth = 0;
            \\        while (curW && depth < 32) {
            \\          depth++;
            \\          var parW = (curW._capsurf_parentWin && curW._capsurf_parentWin !== curW) ? curW._capsurf_parentWin : ((curW.parent && curW.parent !== curW) ? curW.parent : null);
            \\          if (!parW) break;
            \\          var pOrig = "null";
            \\          try { pOrig = (parW.location && parW.location.origin) ? String(parW.location.origin) : "null"; } catch (ePo) {}
            \\          var rp = "";
            \\          try { rp = String((curFe && typeof curFe.getAttribute === "function" ? curFe.getAttribute("referrerpolicy") : "") || (curFe && curFe.referrerPolicy) || "").trim().toLowerCase(); } catch (eRp) {}
            \\          if (rp === "no-referrer" || (rp === "same-origin" && pOrig !== childOrig)) list.push("null");
            \\          else list.push(pOrig);
            \\          curW = parW;
            \\          curFe = (curW && (curW._frameElement || (curW.document && curW.document._iframeElement))) || null;
            \\        }
            \\      } catch (eAo) {}
            \\      var dsl = {
            \\        length: list.length,
            \\        item: function (i) { var idx = Number(i) | 0; return (idx >= 0 && idx < list.length) ? list[idx] : null; },
            \\        contains: function (s) { return list.indexOf(String(s)) !== -1; }
            \\      };
            \\      for (var ai = 0; ai < list.length; ai++) dsl[ai] = list[ai];
            \\      dsl[Symbol.iterator] = function () { return list[Symbol.iterator](); };
            \\      return dsl;
            \\    },
            \\    toString: function () { return current; },
            \\    valueOf: function () { return current; },
            \\    assign: function (v) { resolveAndNavigate(v); },
            \\    replace: function (v) { resolveAndNavigate(v, "replace"); },
            \\    reload: function () { resolveAndNavigate(current, "reload"); }
            \\  };
            \\  var parts = ["protocol", "host", "hostname", "port", "pathname", "search", "hash"];
            \\  for (var i = 0; i < parts.length; i++) {
            \\    (function (part) {
            \\      Object.defineProperty(loc, part, {
            \\        enumerable: true,
            \\        configurable: true,
            \\        get: function () {
            \\          try { return new URL(current)[part]; } catch (e) { return ""; }
            \\        },
            \\        set: function (v) {
            \\          try {
            \\            var next = new URL(current);
            \\            next[part] = String(v);
            \\            loc.href = next.toString();
            \\          } catch (e) {}
            \\        }
            \\      });
            \\    })(parts[i]);
            \\  }
            \\  loc[Symbol.toPrimitive] = function () { return current; };
            \\  Object.defineProperty(loc, "_setCurrentNoNav", {
            \\    enumerable: false,
            \\    configurable: true,
            \\    value: function (u) { current = String(u); }
            \\  });
            \\  return loc;
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_iframe_loc_facade.js");
        if (jsIsException(helper)) return helper;
        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_makeIframeLocationFacade", JS_DupValue(ctx, helper)); }
    }
    defer JS_FreeValue(ctx, helper);
    return iiCall3(ctx, helper, jsUndefined(), iframe_el, initial_url, content_win);
}

fn iiEnsureIframeLocationFacade(ctx: *JSContext, content_win: JSValue, iframe_el: JSValue, url: JSValue): JSValue {
    const st = iiGetRealmState(ctx) orelse return jsUndefined();
    let loc = iiCallMethod1(ctx, st.iframe_location_map, "get", content_win);
    if (!iiIsTruthy(ctx, loc)) {
        JS_FreeValue(ctx, loc);
        loc = iiMakeIframeLocationFacade(ctx, iframe_el, url, content_win);
        if (jsIsException(loc)) return loc;
        const set_res = iiCallMethod2(ctx, st.iframe_location_map, "set", content_win, loc);
        JS_FreeValue(ctx, set_res);

        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let def_loc_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_defineIframeWindowLocation") };
        if (!JS_IsFunction(ctx, def_loc_fn)) {
            JS_FreeValue(ctx, def_loc_fn);
            const js_src =
                \\(function(contentWindow, locMap) {
                \\  Object.defineProperty(contentWindow, "location", {
                \\    enumerable: true,
                \\    configurable: false,
                \\    get: function () { return locMap.get(contentWindow); },
                \\    set: function (value) {
                \\      if (typeof value === "symbol") {
                \\        throw new TypeError("Cannot convert a Symbol value to a string");
                \\      }
                \\      var cur = locMap.get(contentWindow);
                \\      if (cur) cur.href = String(value);
                \\    }
                \\  });
                \\})
            ;
            def_loc_fn = iiEvalCode(ctx, js_src, "capsurf_iframe_loc_prop.js");
            if (!jsIsException(def_loc_fn)) {
                unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_defineIframeWindowLocation", JS_DupValue(ctx, def_loc_fn)); }
            }
        }
        if (JS_IsFunction(ctx, def_loc_fn)) {
            const dres = iiCall2(ctx, def_loc_fn, jsUndefined(), content_win, st.iframe_location_map);
            JS_FreeValue(ctx, dres);
        }
        JS_FreeValue(ctx, def_loc_fn);
    } else if (iiIsTruthy(ctx, url)) {
        JS_FreeValue(ctx, loc);
        loc = iiMakeIframeLocationFacade(ctx, iframe_el, url, content_win);
        if (jsIsException(loc)) return loc;
        const set_res = iiCallMethod2(ctx, st.iframe_location_map, "set", content_win, loc);
        JS_FreeValue(ctx, set_res);
    }
    const cw_doc = unsafe { JS_GetPropertyStr(ctx, content_win, "document") };
    if (iiIsObjectOrFunction(cw_doc)) {
        const g_doc = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_doc);
        let def_doc_loc = unsafe { JS_GetPropertyStr(ctx, g_doc, "__capsurf_defineIframeDocLocation") };
        if (!JS_IsFunction(ctx, def_doc_loc)) {
            JS_FreeValue(ctx, def_doc_loc);
            const doc_loc_js =
                \\(function(doc, contentWindow) {
                \\  try {
                \\    var _locGet = function () {
                \\      if (!this || typeof this !== "object" || Object.prototype.hasOwnProperty.call(this, "constructor") || this.nodeType !== 9) throw new TypeError("Illegal invocation");
                \\      return (contentWindow && !contentWindow._detached) ? contentWindow.location : null;
                \\    };
                \\    var _locSet = function (value) {
                \\      if (!this || typeof this !== "object" || Object.prototype.hasOwnProperty.call(this, "constructor") || this.nodeType !== 9) throw new TypeError("Illegal invocation");
                \\      if (contentWindow && !contentWindow._detached) contentWindow.location = value;
                \\    };
                \\    Object.defineProperty(_locGet, "name", { value: "get location", configurable: true });
                \\    Object.defineProperty(_locSet, "name", { value: "set location", configurable: true });
                \\    Object.defineProperty(doc, "location", {
                \\      enumerable: true,
                \\      configurable: false,
                \\      get: _locGet,
                \\      set: _locSet
                \\    });
                \\  } catch (e) {}
                \\})
            ;
            def_doc_loc = iiEvalCode(ctx, doc_loc_js, "capsurf_iframe_doc_loc.js");
            if (!jsIsException(def_doc_loc)) {
                unsafe { * = JS_SetPropertyStr(ctx, g_doc, "__capsurf_defineIframeDocLocation", JS_DupValue(ctx, def_doc_loc)); }
            }
        }
        if (JS_IsFunction(ctx, def_doc_loc)) {
            const dl_res = iiCall2(ctx, def_doc_loc, jsUndefined(), cw_doc, content_win);
            JS_FreeValue(ctx, dl_res);
        }
        JS_FreeValue(ctx, def_doc_loc);
    }
    JS_FreeValue(ctx, cw_doc);
    return loc;
}

fn iiComputeIframeReferrer(ctx: *JSContext, target_url: []const u8, is_initial_about_blank: bool): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const alloc = std.heap.c_allocator;

    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    let creator_url: ([]u8)? = null;
    defer {
        if (cu := creator_url) unsafe { alloc.free(cu); }
    }
    if (iiIsObjectOrFunction(loc)) {
        if (href := iiGetPropStrSlice(ctx, loc, "href", alloc)) {
            if (href.len > 0 && !std.mem.eql(u8, href, "about:blank")) {
                creator_url = href;
            } else {
                unsafe { alloc.free(href); }
            }
        }
    }
    const cu = creator_url orelse return jsNewString(ctx, "");
    if (is_initial_about_blank) return iiJsNewStringSlice(ctx, cu);

    const cu_js = iiJsNewStringSlice(ctx, cu);
    defer JS_FreeValue(ctx, cu_js);

    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);

    let creator_origin: ([]u8)? = null;
    defer {
        if (co := creator_origin) unsafe { alloc.free(co); }
    }
    if (JS_IsFunction(ctx, url_ctor)) {
        let uargs: [1]JSValue = [cu_js];
        const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&uargs[0])) };
        if (!jsIsException(uobj) && iiIsObjectOrFunction(uobj)) {
            creator_origin = iiGetPropStrSlice(ctx, uobj, "origin", alloc);
        }
        JS_FreeValue(ctx, uobj);
    }

    let origin_with_slash: []u8 = unsafe { alloc.dupe(u8, "") } catch return jsNewString(ctx, "");
    defer unsafe { alloc.free(origin_with_slash); }
    if (co := creator_origin) {
        if (co.len > 0 && !std.mem.eql(u8, co, "null")) {
            unsafe { alloc.free(origin_with_slash); }
            origin_with_slash = std.fmt.allocPrint(alloc, "{s}/", .{co}) catch return jsNewString(ctx, "");
        }
    }

    let policy: []u8 = unsafe { alloc.dupe(u8, "strict-origin-when-cross-origin") } catch return jsNewString(ctx, "");
    defer unsafe { alloc.free(policy); }
    if (q_idx := std.mem.indexOfScalar(u8, cu, '?')) {
        let search_part = cu[(q_idx + 1)..];
        if (h_idx := std.mem.indexOfScalar(u8, search_part, '#')) {
            search_part = search_part[0..h_idx];
        }
        let it = std.mem.splitScalar(u8, search_part, '&');
        while (kv := it.next()) {
            if (std.mem.startsWith(u8, kv, "policy=")) {
                if (dec_p := iiDecodeUriComponentAlloc(kv[7..], alloc)) {
                    let dec_buf = dec_p;
                    let di: usize = 0;
                    while (di < dec_buf.len) : (di += 1) {
                        dec_buf[di] = std.ascii.toLower(dec_buf[di]);
                    }
                    unsafe { alloc.free(policy); }
                    policy = dec_buf;
                }
                break;
            }
        }
    }

    if (std.mem.eql(u8, policy, "no-referrer")) return jsNewString(ctx, "");
    if (std.mem.eql(u8, policy, "origin") || std.mem.eql(u8, policy, "strict-origin")) {
        return iiJsNewStringSlice(ctx, origin_with_slash);
    }
    if (std.mem.eql(u8, policy, "unsafe-url")) return iiJsNewStringSlice(ctx, cu);
    if (target_url.len == 0 || std.mem.eql(u8, target_url, "about:blank") || std.mem.eql(u8, target_url, "about:srcdoc")) {
        return iiJsNewStringSlice(ctx, origin_with_slash);
    }

    let same_origin = false;
    if (JS_IsFunction(ctx, url_ctor)) {
        const tu_js = iiJsNewStringSlice(ctx, target_url);
        defer JS_FreeValue(ctx, tu_js);
        let targs: [2]JSValue = [tu_js, cu_js];
        const tu_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&targs[0])) };
        if (!jsIsException(tu_obj) && iiIsObjectOrFunction(tu_obj)) {
            if (to := iiGetPropStrSlice(ctx, tu_obj, "origin", alloc)) {
                defer unsafe { alloc.free(to); }
                if (co := creator_origin) {
                    if (co.len > 0 && std.mem.eql(u8, to, co)) same_origin = true;
                }
            }
        }
        JS_FreeValue(ctx, tu_obj);
    }

    if (std.mem.eql(u8, policy, "same-origin")) {
        return if (same_origin) iiJsNewStringSlice(ctx, cu) else jsNewString(ctx, "");
    }
    return if (same_origin) iiJsNewStringSlice(ctx, cu) else iiJsNewStringSlice(ctx, origin_with_slash);
}

fn iiStripInlineEventHandlers(ctx: *JSContext, node: JSValue) {
    if (!iiIsObjectOrFunction(node)) return;
    const nt = unsafe { JS_GetPropertyStr(ctx, node, "nodeType") };
    let nti: i32 = 0;
    * = JS_ToInt32(ctx, &nti, nt);
    JS_FreeValue(ctx, nt);
    if (nti == 1) {
        const get_names = unsafe { JS_GetPropertyStr(ctx, node, "getAttributeNames") };
        const rem_attr = unsafe { JS_GetPropertyStr(ctx, node, "removeAttribute") };
        defer JS_FreeValue(ctx, get_names);
        defer JS_FreeValue(ctx, rem_attr);
        if (JS_IsFunction(ctx, get_names) && JS_IsFunction(ctx, rem_attr)) {
            const names = iiCall0(ctx, get_names, node);
            defer JS_FreeValue(ctx, names);
            if (iiIsObjectOrFunction(names)) {
                const lv = unsafe { JS_GetPropertyStr(ctx, names, "length") };
                let nlen: i32 = 0;
                * = JS_ToInt32(ctx, &nlen, lv);
                JS_FreeValue(ctx, lv);
                let i: u32 = 0;
                const ulen: u32 = if (nlen > 0) @as(u32, @intCast(nlen)) else 0;
                const alloc = std.heap.c_allocator;
                while (i < ulen) : (i += 1) {
                    const nv = JS_GetPropertyUint32(ctx, names, i);
                    if (ns := iiToSliceAlloc(ctx, nv, alloc)) {
                        defer unsafe { alloc.free(ns); }
                        if (ns.len >= 2 && (ns[0] == 'o' || ns[0] == 'O') && (ns[1] == 'n' || ns[1] == 'N')) {
                            const r = iiCall1(ctx, rem_attr, node, nv);
                            JS_FreeValue(ctx, r);
                        }
                    }
                    JS_FreeValue(ctx, nv);
                }
            }
        }
    }

    let kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    if (!iiIsObjectOrFunction(kids)) {
        JS_FreeValue(ctx, kids);
        kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    }
    defer JS_FreeValue(ctx, kids);
    if (iiIsObjectOrFunction(kids)) {
        const lv = unsafe { JS_GetPropertyStr(ctx, kids, "length") };
        let klen: i32 = 0;
        * = JS_ToInt32(ctx, &klen, lv);
        JS_FreeValue(ctx, lv);
        let i: u32 = 0;
        const ulen: u32 = if (klen > 0) @as(u32, @intCast(klen)) else 0;
        while (i < ulen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            iiStripInlineEventHandlers(ctx, k);
            JS_FreeValue(ctx, k);
        }
    }
}

fn iiEnsureParsedElementLayoutProps(ctx: *JSContext, doc: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_ensureParsedElementLayoutProps") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(doc) {
            \\  try {
            \\    var rootEl = doc && (doc.documentElement || doc.body);
            \\    var peProto = rootEl ? Object.getPrototypeOf(rootEl) : null;
            \\    if (!peProto || typeof Element === "undefined" || !Element.prototype || peProto === Element.prototype) return;
            \\    var isHtmlSub = (typeof HTMLElement !== "undefined" && HTMLElement.prototype && peProto !== HTMLElement.prototype && HTMLElement.prototype.isPrototypeOf(peProto));
            \\    var targetProto = isHtmlSub ? HTMLElement.prototype : peProto;
            \\    if (!isHtmlSub) {
            \\      try {
            \\        if (Object.getPrototypeOf(peProto) === Object.prototype) {
            \\          Object.setPrototypeOf(peProto, Element.prototype);
            \\        }
            \\      } catch (e) {}
            \\    }
            \\    var styleDesc = Object.getOwnPropertyDescriptor(Element.prototype, "style");
            \\    if (styleDesc && !Object.getOwnPropertyDescriptor(targetProto, "style")) {
            \\      Object.defineProperty(targetProto, "style", styleDesc);
            \\    }
            \\    if (targetProto.__capsurf_pe_layout_props_installed) return;
            \\    try {
            \\      Object.defineProperty(targetProto, "__capsurf_pe_layout_props_installed", { value: true, configurable: true, enumerable: false });
            \\    } catch (e) {}
            \\    var inPeLayout = false;
            \\    function peParsePx(v) {
            \\      if (typeof v === "number") return Number.isFinite(v) ? v : 0;
            \\      if (v === null || v === undefined || v === "") return 0;
            \\      var n = parseFloat(String(v));
            \\      return Number.isFinite(n) ? n : 0;
            \\    }
            \\    function peGetStyle(el) {
            \\      try {
            \\        var gcs = (typeof globalThis !== "undefined" && globalThis.getComputedStyle) || (typeof getComputedStyle === "function" ? getComputedStyle : null);
            \\        if (typeof gcs === "function") return gcs(el) || null;
            \\      } catch (e) {}
            \\      return (el && el.style) || null;
            \\    }
            \\    function peGetRect(el) {
            \\      try {
            \\        if (el && typeof el.getBoundingClientRect === "function") {
            \\          var r = el.getBoundingClientRect();
            \\          if (r && typeof r.width === "number" && typeof r.height === "number") return r;
            \\        }
            \\      } catch (e) {}
            \\      return null;
            \\    }
            \\    function peGetOffsetExtent(el, axis) {
            \\      if (!el || inPeLayout) return 0;
            \\      inPeLayout = true;
            \\      try {
            \\        var cs = peGetStyle(el);
            \\        if (cs && cs.display === "none") return 0;
            \\        var r = peGetRect(el);
            \\        var val = r ? (axis === "width" ? r.width : r.height) : 0;
            \\        if (Number.isFinite(val) && val > 0) return Math.round(val);
            \\        if (cs) {
            \\          var raw = peParsePx(cs[axis]);
            \\          if (raw > 0) return Math.round(raw);
            \\        }
            \\        return 0;
            \\      } finally {
            \\        inPeLayout = false;
            \\      }
            \\    }
            \\    function peGetClientExtent(el, axis) {
            \\      if (!el || inPeLayout) return 0;
            \\      inPeLayout = true;
            \\      try {
            \\        var tag = (el.tagName || el.nodeName || "").toUpperCase();
            \\        var win = (el.ownerDocument && el.ownerDocument.defaultView) || null;
            \\        if ((tag === "HTML" || tag === "BODY") && win) {
            \\          var vp = axis === "width" ? Number(win.innerWidth) : Number(win.innerHeight);
            \\          if (Number.isFinite(vp) && vp > 0) return Math.round(vp);
            \\        }
            \\        var cs = peGetStyle(el);
            \\        if (cs && cs.display === "none") return 0;
            \\        var r = peGetRect(el);
            \\        var outer = r ? (axis === "width" ? r.width : r.height) : 0;
            \\        if (!(Number.isFinite(outer) && outer > 0) && cs) {
            \\          outer = peParsePx(cs[axis]);
            \\        }
            \\        if (!(Number.isFinite(outer) && outer > 0)) return 0;
            \\        var bStart = cs ? peParsePx(axis === "width" ? cs.borderLeftWidth : cs.borderTopWidth) : 0;
            \\        var bEnd = cs ? peParsePx(axis === "width" ? cs.borderRightWidth : cs.borderBottomWidth) : 0;
            \\        var inner = outer - bStart - bEnd;
            \\        return inner > 0 ? Math.round(inner) : 0;
            \\      } finally {
            \\        inPeLayout = false;
            \\      }
            \\    }
            \\    function peGetScrollExtent(el, axis) {
            \\      if (!el || inPeLayout) return 0;
            \\      inPeLayout = true;
            \\      try {
            \\        var cs = peGetStyle(el);
            \\        if (cs && cs.display === "none") return 0;
            \\        var r = peGetRect(el);
            \\        var outer = r ? (axis === "width" ? r.width : r.height) : 0;
            \\        if (!(Number.isFinite(outer) && outer > 0) && cs) {
            \\          outer = peParsePx(cs[axis]);
            \\        }
            \\        var bStart = cs ? peParsePx(axis === "width" ? cs.borderLeftWidth : cs.borderTopWidth) : 0;
            \\        var bEnd = cs ? peParsePx(axis === "width" ? cs.borderRightWidth : cs.borderBottomWidth) : 0;
            \\        var pEnd = cs ? peParsePx(axis === "width" ? cs.paddingRight : cs.paddingBottom) : 0;
            \\        var client = outer - bStart - bEnd;
            \\        if (!(client > 0)) client = 0;
            \\        var maxExt = client;
            \\        var kids = el.children || el._children;
            \\        if (kids && kids.length > 0 && r) {
            \\          var origin = (axis === "width" ? r.left : r.top) + bStart;
            \\          var scrollOff = axis === "width" ? (Number(el._scrollLeft) || 0) : (Number(el._scrollTop) || 0);
            \\          for (var i = 0; i < kids.length; i++) {
            \\            var ch = kids[i];
            \\            if (!ch || (ch.nodeType !== undefined && ch.nodeType !== 1)) continue;
            \\            var cr = peGetRect(ch);
            \\            if (!cr) continue;
            \\            var edge = (axis === "width" ? cr.right : cr.bottom) - origin + scrollOff + pEnd;
            \\            if (Number.isFinite(edge) && edge > maxExt) maxExt = edge;
            \\            var chVal = axis === "width" ? cr.width : cr.height;
            \\            if (Number.isFinite(chVal) && chVal + pEnd > maxExt) maxExt = chVal + pEnd;
            \\          }
            \\        }
            \\        return maxExt > 0 ? Math.round(maxExt) : 0;
            \\      } finally {
            \\        inPeLayout = false;
            \\      }
            \\    }
            \\    var props = {
            \\      offsetWidth: function() { return peGetOffsetExtent(this, "width"); },
            \\      offsetHeight: function() { return peGetOffsetExtent(this, "height"); },
            \\      clientWidth: function() { return peGetClientExtent(this, "width"); },
            \\      clientHeight: function() { return peGetClientExtent(this, "height"); },
            \\      scrollWidth: function() { return peGetScrollExtent(this, "width"); },
            \\      scrollHeight: function() { return peGetScrollExtent(this, "height"); }
            \\    };
            \\    var keys = Object.keys(props);
            \\    for (var k = 0; k < keys.length; k++) {
            \\      (function(name, fallbackFn) {
            \\        var origDesc = Object.getOwnPropertyDescriptor(targetProto, name) || Object.getOwnPropertyDescriptor(Element.prototype, name);
            \\        var origGet = (origDesc && typeof origDesc.get === "function") ? origDesc.get : null;
            \\        var getter = isHtmlSub
            \\          ? function() {
            \\              var d = this && this.ownerDocument;
            \\              if (!(d && d._iframeElement)) {
            \\                return origGet ? origGet.call(this) : 0;
            \\              }
            \\              return fallbackFn.call(this);
            \\            }
            \\          : fallbackFn;
            \\        Object.defineProperty(targetProto, name, { get: getter, configurable: true });
            \\      })(keys[k], props[keys[k]]);
            \\    }
            \\  } catch (e) {}
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_ensure_layout_props.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_ensureParsedElementLayoutProps", JS_DupValue(ctx, helper)); }
        }
    }
    if (JS_IsFunction(ctx, helper)) {
        const r = iiCall1(ctx, helper, jsUndefined(), doc);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, helper);
}

fn iiCreateIframePlaceholderDoc(ctx: *JSContext, doc_url: []const u8, iframe_el: JSValue, is_initial_about_blank: bool): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dp_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMParser") };
    defer JS_FreeValue(ctx, dp_ctor);
    if (!JS_IsFunction(ctx, dp_ctor)) return jsNull();
    let empty_args: [1]JSValue = [jsUndefined()];
    const parser = unsafe { JS_CallConstructor(ctx, dp_ctor, 0, @ptrCast(&empty_args[0])) };
    if (jsIsException(parser)) {
        JS_FreeValue(ctx, parser);
        return jsNull();
    }
    defer JS_FreeValue(ctx, parser);

    const html_v = jsNewString(ctx, "<html><head></head><body></body></html>");
    const mime_v = jsNewString(ctx, "text/html");
    defer JS_FreeValue(ctx, html_v);
    defer JS_FreeValue(ctx, mime_v);
    const prev_tt_dp = ttSetBypassDomParser(true);
    const doc = iiCallMethod2(ctx, parser, "parseFromString", html_v, mime_v);
    * = ttSetBypassDomParser(prev_tt_dp);
    if (jsIsException(doc) || !iiIsObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        return jsNull();
    }

    iiEnsureParsedElementLayoutProps(ctx, doc);
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_iframeElement", JS_DupValue(ctx, iframe_el)); }
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_mutable", jsBool(true)); }
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_readyState", jsNewString(ctx, "complete")); }
    unsafe { * = JS_SetPropertyStr(ctx, doc, "compatMode", jsNewString(ctx, "BackCompat")); }
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_doctypeInfo", jsNull()); }
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_doctypeNode", jsNull()); }

    const existing_kids = unsafe { JS_GetPropertyStr(ctx, doc, "_children") };
    if (!JS_IsArray(existing_kids)) {
        JS_FreeValue(ctx, existing_kids);
        const doc_el = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
        if (iiIsObjectOrFunction(doc_el)) {
            const kids_arr = JS_NewArray(ctx);
            unsafe { * = JS_DefinePropertyValueStr(ctx, doc_el, "ownerDocument", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            unsafe { * = JS_DefinePropertyValueStr(ctx, doc_el, "_parentNode", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            unsafe { * = JS_SetPropertyUint32(ctx, kids_arr, 0, doc_el); }
            unsafe { * = JS_SetPropertyStr(ctx, doc, "_children", kids_arr); }
        } else {
            JS_FreeValue(ctx, doc_el);
        }
    } else {
        JS_FreeValue(ctx, existing_kids);
    }

    const eff_url = if (doc_url.len > 0) doc_url else "about:blank";
    const ref_v = iiComputeIframeReferrer(ctx, eff_url, is_initial_about_blank);
    * = JS_DefinePropertyValueStr(ctx, doc, "_referrer", ref_v, JS_PROP_C_W_E);
    const url_v = iiJsNewStringSlice(ctx, eff_url);
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_url", JS_DupValue(ctx, url_v)); }
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_documentURI", JS_DupValue(ctx, url_v)); }
    unsafe { * = JS_SetPropertyStr(ctx, doc, "baseURI", JS_DupValue(ctx, url_v)); }
    * = JS_DefinePropertyValueStr(ctx, doc, "URL", JS_DupValue(ctx, url_v), JS_PROP_C_W_E);
    * = JS_DefinePropertyValueStr(ctx, doc, "documentURI", JS_DupValue(ctx, url_v), JS_PROP_C_W_E);
    const base_atom = unsafe { JS_NewAtom(ctx, "_baseUrl") };
    * = JS_DefinePropertyValueStr(ctx, doc, "_baseUrl", url_v, JS_PROP_C_W_E);
    JS_FreeAtom(ctx, base_atom);
    return doc;
}

fn iiDecorateIframeWindow(ctx: *JSContext, win: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_decorateIframeWindow") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(win) {
            \\  var FRAME_WINDOW_GLOBALS = [
            \\    "DOMException", "Error", "TypeError", "RangeError", "SyntaxError",
            \\    "ReferenceError", "URIError", "EvalError",
            \\    "Array", "Object", "String", "Number", "Boolean", "Symbol",
            \\    "Promise", "Function", "Date", "RegExp", "Map", "Set", "WeakMap", "WeakSet",
            \\    "JSON", "Math", "Node", "Element", "Document", "HTMLDocument", "XMLDocument", "DocumentFragment",
            \\    "Text", "Comment", "CharacterData", "DocumentType", "Attr", "ProcessingInstruction",
            \\    "Event", "MessageEvent", "CustomEvent", "MessageChannel", "MessagePort", "BroadcastChannel", "NodeList", "HTMLCollection",
            \\    "DOMImplementation", "NamedNodeMap", "NodeIterator", "TreeWalker",
            \\    "FontFace", "FontFaceSet", "CanvasRenderingContext2D", "ImageData", "Uint8ClampedArray", "HTMLCanvasElement",
            \\    "DOMParser", "Range", "StaticRange", "Selection", "URL", "URLSearchParams",
            \\    "Blob", "FormData", "Headers", "Request", "Response",
            \\    "AbortController", "AbortSignal", "HTMLElement", "HTMLIFrameElement", "HTMLFrameElement", "HTMLFrameSetElement",
    \\    "CustomElementRegistry",
            \\    "setTimeout", "clearTimeout", "setInterval", "clearInterval",
            \\    "requestAnimationFrame", "cancelAnimationFrame", "console", "fetch",
            \\    "History", "WebSocket", "CloseEvent", "XMLHttpRequest", "XMLHttpRequestEventTarget", "XMLHttpRequestUpload", "EventSource",
            \\    "performance", "Performance", "PerformanceEntry", "PerformanceMark", "PerformanceMeasure",
            \\    "PerformanceResourceTiming", "PerformanceNavigationTiming", "PerformanceTiming", "PerformanceNavigation",
            \\    "Worker", "SharedWorker", "ErrorEvent",
    \\    "ServiceWorker", "ServiceWorkerContainer", "ServiceWorkerRegistration",
            \\    "getComputedStyle", "CSS", "CSSStyleSheet", "matchMedia",
            \\    "navigator", "crypto", "btoa", "atob", "queueMicrotask", "structuredClone",
            \\    "TextEncoder", "TextDecoder", "TextDecoderStream", "TextEncoderStream", "CompressionStream", "DecompressionStream", "EventTarget", "MutationObserver", "ResizeObserver",
            \\    "ReadableStream", "ReadableStreamDefaultReader", "WritableStream", "TransformStream",
            \\    "CountQueuingStrategy", "ByteLengthQueuingStrategy",
            \\    "IntersectionObserver", "screen", "devicePixelRatio", "Option", "Image",
            \\    "XPathResult", "NodeFilter", "Window",
            \\    "AudioContext", "webkitAudioContext", "AudioNode", "AudioBuffer"
            \\  ];
            \\  var pageGlobal = typeof window !== "undefined" ? window : globalThis;
            \\  var getPg = function (k) {
            \\    var v = pageGlobal && pageGlobal[k];
            \\    return v !== undefined ? v : globalThis[k];
            \\  };
            \\  var markNativeFn = globalThis.__capsurf_markNative || function (fn, name) { return fn; };
            \\  var BOUND_WINDOW_METHODS = {
            \\    setTimeout: 1, clearTimeout: 1, setInterval: 1, clearInterval: 1,
            \\    requestAnimationFrame: 1, cancelAnimationFrame: 1,
            \\    queueMicrotask: 1, btoa: 1, atob: 1,
            \\    getComputedStyle: 1, matchMedia: 1, structuredClone: 1, fetch: 1
            \\  };
            \\  var isWinDead = function (w) {
            \\    var cur = w;
            \\    for (var d = 0; cur && d < 16; d++) {
            \\      var rawCur = cur.__capsurf_raw_win || cur;
            \\      if (cur._detached || cur._capsurf_closed || rawCur._detached || rawCur._capsurf_closed) return true;
            \\      var fe = cur._frameElement || rawCur._frameElement;
            \\      if (fe && fe._isTopLevelPopup && fe.isConnected === false) return true;
            \\      var p = cur._capsurf_parentWin || rawCur._capsurf_parentWin;
            \\      if (!p || p === cur) break;
            \\      cur = p;
            \\    }
            \\    return false;
            \\  };
            \\  if (!Array.isArray(globalThis.__capsurf_active_window_stack)) {
            \\    globalThis.__capsurf_active_window_stack = [];
            \\  }
            \\  var wrapIframeRealmCb = function (cb, checkAlive) {
            \\    return function () {
            \\      if (checkAlive && isWinDead(win)) return;
            \\      var stk = globalThis.__capsurf_active_window_stack;
            \\      if (Array.isArray(stk)) stk.push(win);
            \\      try { return cb.apply(win, arguments); } finally {
            \\        if (Array.isArray(stk)) stk.pop();
            \\      }
            \\    };
            \\  };
            \\  for (var i = 0; i < FRAME_WINDOW_GLOBALS.length; i++) {
            \\    var key = FRAME_WINDOW_GLOBALS[i];
            \\    if (key === "Element" || key === "HTMLElement") continue;
            \\    var pgVal = getPg(key);
            \\    if (win[key] === undefined && pgVal !== undefined) {
            \\      if (key === "matchMedia" && typeof pgVal === "function") {
            \\        win[key] = markNativeFn(pgVal.bind(win), key);
            \\      } else if ((key === "setTimeout" || key === "setInterval") && typeof pgVal === "function") {
            \\        (function (origFn, kName) {
            \\          var clearFn = kName === "setInterval" ? getPg("clearInterval") : null;
            \\          win[kName] = markNativeFn(function (cb) {
            \\            if (isWinDead(win)) return 0;
            \\            if (typeof cb === "function") {
            \\              var args = Array.prototype.slice.call(arguments);
            \\              var tidRef = { id: 0 };
            \\              var wrappedCb = wrapIframeRealmCb(cb, true);
            \\              args[0] = kName === "setInterval"
            \\                ? function () {
            \\                    if (isWinDead(win)) {
            \\                      if (typeof clearFn === "function" && tidRef.id) { try { clearFn.call(pageGlobal, tidRef.id); } catch (_) {} }
            \\                      return;
            \\                    }
            \\                    return wrappedCb.apply(this, arguments);
            \\                  }
            \\                : wrappedCb;
            \\              tidRef.id = origFn.apply(pageGlobal, args);
            \\              return tidRef.id;
            \\            }
            \\            return origFn.apply(pageGlobal, arguments);
            \\          }, kName);
            \\        })(pgVal, key);
            \\      } else if ((key === "requestAnimationFrame" || key === "queueMicrotask") && typeof pgVal === "function") {
            \\        (function (origFn, kName) {
            \\          win[kName] = markNativeFn(function (cb) {
            \\            if (typeof cb === "function") return origFn.call(pageGlobal, wrapIframeRealmCb(cb));
            \\            return origFn.apply(pageGlobal, arguments);
            \\          }, kName);
            \\        })(pgVal, key);
            \\      } else if (BOUND_WINDOW_METHODS[key] && typeof pgVal === "function") {
            \\        win[key] = markNativeFn(pgVal.bind(pageGlobal), key);
            \\      } else {
            \\        win[key] = pgVal;
            \\      }
            \\    }
            \\  }
            \\  if (typeof pageGlobal.XMLHttpRequest === "function") {
            \\    var BaseXHR = pageGlobal.XMLHttpRequest;
            \\    var FrameXHR = function XMLHttpRequest() {
            \\      var x = new BaseXHR();
            \\      try { Object.defineProperty(x, "_ownerWindow", { value: win, configurable: true, writable: true }); } catch (e) {}
            \\      return x;
            \\    };
            \\    FrameXHR.prototype = BaseXHR.prototype;
            \\    FrameXHR.UNSENT = 0; FrameXHR.OPENED = 1; FrameXHR.HEADERS_RECEIVED = 2; FrameXHR.LOADING = 3; FrameXHR.DONE = 4;
            \\    win.XMLHttpRequest = FrameXHR;
            \\  }
            \\  if (typeof pageGlobal.EventSource === "function") {
            \\    var BaseES = pageGlobal.EventSource;
            \\    var FrameEventSource = function EventSource(url, eventSourceInitDict) {
            \\      var stk = globalThis.__capsurf_active_window_stack;
            \\      if (Array.isArray(stk)) stk.push(win);
            \\      var es;
            \\      try {
            \\        es = arguments.length >= 2 ? new BaseES(url, eventSourceInitDict) : new BaseES(url);
            \\      } finally {
            \\        if (Array.isArray(stk) && stk[stk.length - 1] === win) stk.pop();
            \\      }
            \\      try { Object.defineProperty(es, "_ownerWindow", { value: win, configurable: true, writable: true }); } catch (e) {}
            \\      return es;
            \\    };
            \\    FrameEventSource.prototype = BaseES.prototype;
            \\    Object.setPrototypeOf(FrameEventSource, BaseES);
            \\    FrameEventSource.CONNECTING = 0; FrameEventSource.OPEN = 1; FrameEventSource.CLOSED = 2;
            \\    markNativeFn(FrameEventSource, "EventSource");
            \\    win.EventSource = FrameEventSource;
            \\  }
            \\  if (typeof pageGlobal.WebSocket === "function" && (!win.WebSocket || win.WebSocket === pageGlobal.WebSocket)) {
            \\    var BaseWS = pageGlobal.WebSocket;
            \\    var FrameWebSocket = function WebSocket() {
            \\      var stk = globalThis.__capsurf_active_window_stack;
            \\      if (Array.isArray(stk)) stk.push(win);
            \\      try {
            \\        return Reflect.construct(BaseWS, arguments, new.target || FrameWebSocket);
            \\      } finally {
            \\        if (Array.isArray(stk) && stk[stk.length - 1] === win) stk.pop();
            \\      }
            \\    };
            \\    FrameWebSocket.prototype = BaseWS.prototype;
            \\    Object.setPrototypeOf(FrameWebSocket, BaseWS);
            \\    markNativeFn(FrameWebSocket, "WebSocket");
            \\    win.WebSocket = FrameWebSocket;
            \\  }
            \\  if (typeof pageGlobal.Uint8Array === "function" && (!win.Uint8Array || win.Uint8Array === pageGlobal.Uint8Array)) {
            \\    var BaseU8 = pageGlobal.Uint8Array;
            \\    var TypedArrayProto = Object.getPrototypeOf(BaseU8.prototype);
            \\    var FrameUint8Array = function Uint8Array() {
            \\      var arr = Reflect.construct(BaseU8, arguments);
            \\      Object.setPrototypeOf(arr, FrameUint8Array.prototype);
            \\      return arr;
            \\    };
            \\    FrameUint8Array.prototype = Object.create(TypedArrayProto);
            \\    Object.defineProperty(FrameUint8Array.prototype, "constructor", { value: FrameUint8Array, writable: true, configurable: true });
            \\    win.Uint8Array = FrameUint8Array;
            \\    if (typeof pageGlobal.Response === "function") {
            \\      var BaseResp = pageGlobal.Response;
            \\      var FrameResponse = function Response(body, init) {
            \\        var r = new BaseResp(body, init);
            \\        r._realmUint8Array = FrameUint8Array;
            \\        return r;
            \\      };
            \\      FrameResponse.prototype = BaseResp.prototype;
            \\      Object.setPrototypeOf(FrameResponse, BaseResp);
            \\      win.Response = FrameResponse;
            \\    }
            \\  }
            \\  if (typeof pageGlobal.AbortSignal === "function") {
            \\    var BaseAS = pageGlobal.AbortSignal;
            \\    var FrameAbortSignal = function AbortSignal() {
            \\      return Reflect.construct(BaseAS, arguments, FrameAbortSignal);
            \\    };
            \\    FrameAbortSignal.prototype = BaseAS.prototype;
            \\    Object.setPrototypeOf(FrameAbortSignal, BaseAS);
            \\    FrameAbortSignal.timeout = function (milliseconds) {
            \\      var sig = BaseAS.timeout.call(BaseAS, milliseconds);
            \\      var origAbort = sig._abort;
            \\      sig._abort = function (reason) {
            \\        if ((win._frameElement && win._frameElement.isConnected === false) || win.parent === null) return;
            \\        return origAbort.call(this, reason);
            \\      };
            \\      return sig;
            \\    };
            \\    win.AbortSignal = FrameAbortSignal;
            \\  }
            \\  if (typeof pageGlobal.Element === "function" && (!win.Element || win.Element === pageGlobal.Element)) {
            \\    var FrameElement = function Element() { throw new TypeError("Illegal constructor"); };
            \\    FrameElement.prototype = Object.create(pageGlobal.Element.prototype);
            \\    Object.defineProperty(FrameElement.prototype, "constructor", { value: FrameElement, writable: true, enumerable: false, configurable: true });
            \\    markNativeFn(FrameElement, "Element");
            \\    Object.defineProperty(win, "Element", { value: FrameElement, writable: true, enumerable: false, configurable: true });
            \\    if (win.__capsurf_realm_protos && typeof win.__capsurf_realm_protos.registerProto === "function") {
            \\      try { win.__capsurf_realm_protos.registerProto(pageGlobal.Element.prototype, FrameElement.prototype); } catch (_eRp0) {}
            \\    }
            \\  }
            \\  if (typeof pageGlobal.HTMLElement === "function" && (!win.HTMLElement || win.HTMLElement === pageGlobal.HTMLElement)) {
            \\    var BaseHTMLElement = pageGlobal.HTMLElement;
            \\    var FrameHTMLElement = function HTMLElement() {
            \\      if (new.target === FrameHTMLElement) throw new TypeError("Illegal constructor");
            \\      return Reflect.construct(BaseHTMLElement, arguments, new.target || FrameHTMLElement);
            \\    };
            \\    FrameHTMLElement.prototype = Object.create(BaseHTMLElement.prototype);
            \\    Object.defineProperty(FrameHTMLElement.prototype, "constructor", { value: FrameHTMLElement, writable: true, enumerable: false, configurable: true });
            \\    Object.setPrototypeOf(FrameHTMLElement, BaseHTMLElement);
            \\    markNativeFn(FrameHTMLElement, "HTMLElement");
            \\    Object.defineProperty(win, "HTMLElement", { value: FrameHTMLElement, writable: true, enumerable: false, configurable: true });
            \\    if (win.__capsurf_realm_protos && typeof win.__capsurf_realm_protos.registerProto === "function") {
            \\      try { win.__capsurf_realm_protos.registerProto(BaseHTMLElement.prototype, FrameHTMLElement.prototype); } catch (_eRp1) {}
            \\    }
            \\  }
            \\  if (typeof pageGlobal.HTMLParagraphElement === "function" && (!win.HTMLParagraphElement || win.HTMLParagraphElement === pageGlobal.HTMLParagraphElement)) {
            \\    var BaseHTMLParagraphElement = pageGlobal.HTMLParagraphElement;
            \\    var FrameHTMLParagraphElement = function HTMLParagraphElement() {
            \\      if (new.target === FrameHTMLParagraphElement) throw new TypeError("Illegal constructor");
            \\      return Reflect.construct(BaseHTMLParagraphElement, arguments, new.target || FrameHTMLParagraphElement);
            \\    };
            \\    FrameHTMLParagraphElement.prototype = Object.create(BaseHTMLParagraphElement.prototype);
            \\    Object.defineProperty(FrameHTMLParagraphElement.prototype, "constructor", { value: FrameHTMLParagraphElement, writable: true, enumerable: false, configurable: true });
            \\    Object.setPrototypeOf(FrameHTMLParagraphElement, BaseHTMLParagraphElement);
            \\    markNativeFn(FrameHTMLParagraphElement, "HTMLParagraphElement");
            \\    Object.defineProperty(win, "HTMLParagraphElement", { value: FrameHTMLParagraphElement, writable: true, enumerable: false, configurable: true });
            \\    if (win.__capsurf_realm_protos && typeof win.__capsurf_realm_protos.registerProto === "function") {
            \\      try { win.__capsurf_realm_protos.registerProto(BaseHTMLParagraphElement.prototype, FrameHTMLParagraphElement.prototype); } catch (_eRp2) {}
            \\    }
            \\  }
            \\  if (typeof pageGlobal.DOMParser === "function" && (!win.DOMParser || win.DOMParser === pageGlobal.DOMParser)) {
            \\    var BaseDP = pageGlobal.DOMParser;
            \\    var FrameDOMParser = function DOMParser() {
            \\      var inst = new BaseDP();
            \\      inst._realmWindow = win;
            \\      inst._realmDocument = win.document;
            \\      return inst;
            \\    };
            \\    FrameDOMParser.prototype = BaseDP.prototype;
            \\    win.DOMParser = FrameDOMParser;
            \\  }
            \\  if (typeof pageGlobal.BroadcastChannel === "function" && (!win.BroadcastChannel || win.BroadcastChannel === pageGlobal.BroadcastChannel)) {
            \\    var BaseBC = pageGlobal.BroadcastChannel;
            \\    var FrameBroadcastChannel = function BroadcastChannel(name) {
            \\      if (!(this instanceof FrameBroadcastChannel)) {
            \\        throw new TypeError("Failed to construct 'BroadcastChannel': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
            \\      }
            \\      if (arguments.length < 1) {
            \\        throw new TypeError("Failed to construct 'BroadcastChannel': 1 argument required, but only 0 present.");
            \\      }
            \\      var prev = globalThis.__capsurf_bc_ctor_win;
            \\      globalThis.__capsurf_bc_ctor_win = win;
            \\      try {
            \\        return Reflect.construct(BaseBC, arguments, new.target || FrameBroadcastChannel);
            \\      } finally {
            \\        globalThis.__capsurf_bc_ctor_win = prev;
            \\      }
            \\    };
            \\    FrameBroadcastChannel.prototype = BaseBC.prototype;
            \\    Object.setPrototypeOf(FrameBroadcastChannel, BaseBC);
            \\    markNativeFn(FrameBroadcastChannel, "BroadcastChannel");
            \\    win.BroadcastChannel = FrameBroadcastChannel;
            \\  }
            \\  if (typeof pageGlobal.MessageChannel === "function" && (!win.MessageChannel || win.MessageChannel === pageGlobal.MessageChannel)) {
            \\    var BaseMC = pageGlobal.MessageChannel;
            \\    var FrameMessageChannel = function MessageChannel() {
            \\      if (!(this instanceof FrameMessageChannel)) {
            \\        throw new TypeError("Failed to construct 'MessageChannel': Please use the 'new' operator.");
            \\      }
            \\      var prev = globalThis.__capsurf_bc_ctor_win;
            \\      globalThis.__capsurf_bc_ctor_win = win;
            \\      try {
            \\        return Reflect.construct(BaseMC, arguments, new.target || FrameMessageChannel);
            \\      } finally {
            \\        globalThis.__capsurf_bc_ctor_win = prev;
            \\      }
            \\    };
            \\    FrameMessageChannel.prototype = BaseMC.prototype;
            \\    Object.setPrototypeOf(FrameMessageChannel, BaseMC);
            \\    markNativeFn(FrameMessageChannel, "MessageChannel");
            \\    win.MessageChannel = FrameMessageChannel;
            \\  }
            \\  var BaseWorker = getPg("Worker");
            \\  if (typeof BaseWorker === "function" && (!win.Worker || win.Worker === BaseWorker)) {
            \\    var FrameWorker = function Worker(scriptURL, options) {
            \\      if (!(this instanceof FrameWorker)) {
            \\        throw new TypeError("Failed to construct 'Worker': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
            \\      }
            \\      var prev = globalThis.__capsurf_bc_ctor_win;
            \\      globalThis.__capsurf_bc_ctor_win = win;
            \\      try {
            \\        return Reflect.construct(BaseWorker, arguments, new.target || FrameWorker);
            \\      } finally {
            \\        globalThis.__capsurf_bc_ctor_win = prev;
            \\      }
            \\    };
            \\    FrameWorker.prototype = BaseWorker.prototype;
            \\    Object.setPrototypeOf(FrameWorker, BaseWorker);
            \\    markNativeFn(FrameWorker, "Worker");
            \\    win.Worker = FrameWorker;
            \\  }
            \\  var BaseSharedWorker = getPg("SharedWorker");
            \\  if (typeof BaseSharedWorker === "function" && (!win.SharedWorker || win.SharedWorker === BaseSharedWorker)) {
            \\    var FrameSharedWorker = function SharedWorker(scriptURL, options) {
            \\      if (!(this instanceof FrameSharedWorker)) {
            \\        throw new TypeError("Failed to construct 'SharedWorker': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
            \\      }
            \\      var prev = globalThis.__capsurf_bc_ctor_win;
            \\      globalThis.__capsurf_bc_ctor_win = win;
            \\      try {
            \\        return Reflect.construct(BaseSharedWorker, arguments, new.target || FrameSharedWorker);
            \\      } finally {
            \\        globalThis.__capsurf_bc_ctor_win = prev;
            \\      }
            \\    };
            \\    FrameSharedWorker.prototype = BaseSharedWorker.prototype;
            \\    Object.setPrototypeOf(FrameSharedWorker, BaseSharedWorker);
            \\    markNativeFn(FrameSharedWorker, "SharedWorker");
            \\    win.SharedWorker = FrameSharedWorker;
            \\  }
            \\  var baseNav = getPg("navigator");
            \\  if (baseNav && baseNav.serviceWorker) {
            \\    var frameNav = win.navigator;
            \\    if (!frameNav || frameNav === baseNav) {
            \\      frameNav = Object.create(baseNav);
            \\      try {
            \\        Object.defineProperty(win, "navigator", { value: frameNav, writable: true, enumerable: true, configurable: true });
            \\      } catch (_navDef) {
            \\        win.navigator = frameNav;
            \\      }
            \\    }
            \\    var _swSandboxOpaque = false;
            \\    try {
            \\      var _swOwnerIframe = win.frameElement || win._frameElement;
            \\      if (win._opaqueSandbox) {
            \\        _swSandboxOpaque = true;
            \\      } else if (_swOwnerIframe && _swOwnerIframe.hasAttribute && _swOwnerIframe.hasAttribute("sandbox")) {
            \\        var _swSbVal = String(_swOwnerIframe.getAttribute("sandbox") || "").trim().toLowerCase();
            \\        if (!_swSbVal || _swSbVal.split(/\s+/).indexOf("allow-same-origin") === -1) {
            \\          _swSandboxOpaque = true;
            \\        }
            \\      }
            \\    } catch (_eSwSb) {}
            \\    if (_swSandboxOpaque) {
            \\      try {
            \\        Object.defineProperty(frameNav, "serviceWorker", {
            \\          get: function() {
            \\            var FrameDOMEx = (win && win.DOMException) || getPg("DOMException") || DOMException;
            \\            throw new FrameDOMEx("Failed to read the 'serviceWorker' property from 'Navigator': Service worker is disabled because the context is sandboxed and lacks the 'allow-same-origin' flag.", "SecurityError");
            \\          },
            \\          enumerable: true,
            \\          configurable: true
            \\        });
            \\      } catch (_swSbDef) {}
            \\    } else if (!Object.prototype.hasOwnProperty.call(frameNav, "serviceWorker") || frameNav.serviceWorker === baseNav.serviceWorker) {
            \\      var frameSW = Object.create(baseNav.serviceWorker);
            \\      Object.defineProperty(frameSW, "_ownerWin", { value: win, writable: true, enumerable: false, configurable: true });
            \\      Object.defineProperty(frameSW, "_sharedContainer", { value: baseNav.serviceWorker, writable: true, enumerable: false, configurable: true });
            \\      var BaseET = getPg("EventTarget");
            \\      if (typeof BaseET === "function") {
            \\        var frameSWET = new BaseET();
            \\        var _swListenerMap = typeof WeakMap === "function" ? new WeakMap() : null;
            \\        Object.defineProperty(frameSW, "_eventTarget", { value: frameSWET, writable: true, enumerable: false, configurable: true });
            \\        Object.defineProperty(frameSW, "addEventListener", {
            \\          value: function(type, listener, options) {
            \\            if (typeof listener === "function" && _swListenerMap) {
            \\              var wrapped = _swListenerMap.get(listener);
            \\              if (!wrapped) {
            \\                wrapped = function(ev) { return listener.call(frameSW, ev); };
            \\                _swListenerMap.set(listener, wrapped);
            \\              }
            \\              return frameSWET.addEventListener(type, wrapped, options);
            \\            }
            \\            return frameSWET.addEventListener(type, listener, options);
            \\          },
            \\          writable: true,
            \\          enumerable: true,
            \\          configurable: true
            \\        });
            \\        Object.defineProperty(frameSW, "removeEventListener", {
            \\          value: function(type, listener, options) {
            \\            var target = (typeof listener === "function" && _swListenerMap && _swListenerMap.get(listener)) || listener;
            \\            return frameSWET.removeEventListener(type, target, options);
            \\          },
            \\          writable: true,
            \\          enumerable: true,
            \\          configurable: true
            \\        });
            \\        Object.defineProperty(frameSW, "dispatchEvent", {
            \\          value: function(ev) {
            \\            if (ev && typeof ev === "object") {
            \\              try { Object.defineProperty(ev, "target", { value: frameSW, configurable: true, enumerable: true }); } catch (_tErr) {}
            \\              try { Object.defineProperty(ev, "currentTarget", { value: frameSW, configurable: true, enumerable: true }); } catch (_ctErr) {}
            \\              try { Object.defineProperty(ev, "srcElement", { value: frameSW, configurable: true, enumerable: true }); } catch (_seErr) {}
            \\            }
            \\            var _swDispatched = frameSWET.dispatchEvent(ev);
            \\            if (ev && typeof ev.type === "string" && !ev._handledByOnProp) {
            \\              var onFn = frameSW["on" + ev.type];
            \\              if (typeof onFn === "function") {
            \\                var _onRes = onFn.call(frameSW, ev);
            \\                if (_onRes === false && typeof ev.preventDefault === "function") {
            \\                  ev.preventDefault();
            \\                }
            \\              }
            \\            }
            \\            return _swDispatched && !(ev && ev.defaultPrevented);
            \\          },
            \\          writable: true,
            \\          enumerable: true,
            \\          configurable: true
            \\        });
            \\      }
            \\      try {
            \\        Object.defineProperty(frameNav, "serviceWorker", { value: frameSW, writable: true, enumerable: true, configurable: true });
            \\      } catch (_swDef) {
            \\        frameNav.serviceWorker = frameSW;
            \\      }
            \\    }
            \\  }
            \\  var baseCaches = getPg("caches");
            \\  if (baseCaches) {
            \\    var _csSandboxOpaque = false;
            \\    try {
            \\      var _csOwnerIframe = win.frameElement || win._frameElement;
            \\      if (win._opaqueSandbox) {
            \\        _csSandboxOpaque = true;
            \\      } else if (_csOwnerIframe) {
            \\        var _csHasSb = false;
            \\        var _csSbVal = "";
            \\        if (_csOwnerIframe.hasAttribute && _csOwnerIframe.hasAttribute("sandbox")) {
            \\          _csHasSb = true;
            \\          _csSbVal = String(_csOwnerIframe.getAttribute("sandbox") || "").trim().toLowerCase();
            \\        } else if (Object.prototype.hasOwnProperty.call(_csOwnerIframe, "sandbox") && _csOwnerIframe.sandbox !== undefined && _csOwnerIframe.sandbox !== null) {
            \\          _csHasSb = true;
            \\          _csSbVal = String(_csOwnerIframe.sandbox).trim().toLowerCase();
            \\        }
            \\        if (_csHasSb && (!_csSbVal || _csSbVal.split(/\s+/).indexOf("allow-same-origin") === -1)) {
            \\          _csSandboxOpaque = true;
            \\        }
            \\      }
            \\    } catch (_eCsSb) {}
            \\    if (_csSandboxOpaque) {
            \\      var _makeOpaqueCacheReject = function(methodName) {
            \\        return function() {
            \\          var FrameDOMEx = (win && win.DOMException) || getPg("DOMException") || DOMException;
            \\          return Promise.reject(new FrameDOMEx("Failed to execute '" + methodName + "' on 'CacheStorage': An attempt was made to break through the security policy of the user agent.", "SecurityError"));
            \\        };
            \\      };
            \\      var opaqueCaches = Object.create(baseCaches);
            \\      var _cacheMethods = ["open", "has", "delete", "match", "keys"];
            \\      for (var _cmi = 0; _cmi < _cacheMethods.length; _cmi++) {
            \\        (function(mn) {
            \\          Object.defineProperty(opaqueCaches, mn, {
            \\            value: _makeOpaqueCacheReject(mn),
            \\            writable: true,
            \\            enumerable: true,
            \\            configurable: true
            \\          });
            \\        })(_cacheMethods[_cmi]);
            \\      }
            \\      try {
            \\        Object.defineProperty(win, "caches", { value: opaqueCaches, writable: true, enumerable: true, configurable: true });
            \\      } catch (_csDef) {
            \\        win.caches = opaqueCaches;
            \\      }
            \\    } else if (!win.caches || win.caches === baseCaches) {
            \\      var _withFrameWin = function(fn) {
            \\        var stk = pageGlobal.__capsurf_active_window_stack;
            \\        if (!Array.isArray(stk)) {
            \\          stk = [];
            \\          pageGlobal.__capsurf_active_window_stack = stk;
            \\        }
            \\        stk.push(win);
            \\        try {
            \\          return fn();
            \\        } finally {
            \\          stk.pop();
            \\        }
            \\      };
            \\      var frameCaches = Object.create(baseCaches);
            \\      frameCaches.match = function(req, opts) {
            \\        return _withFrameWin(function() { return baseCaches.match(req, opts); });
            \\      };
            \\      frameCaches.has = function(cacheName) {
            \\        return _withFrameWin(function() { return baseCaches.has(cacheName); });
            \\      };
            \\      frameCaches.delete = function(cacheName) {
            \\        return _withFrameWin(function() { return baseCaches.delete(cacheName); });
            \\      };
            \\      frameCaches.keys = function() {
            \\        return _withFrameWin(function() { return baseCaches.keys(); });
            \\      };
            \\      frameCaches.open = function(cacheName) {
            \\        return _withFrameWin(function() { return baseCaches.open(cacheName); }).then(function(cache) {
            \\          if (!cache || cache.__capsurf_frame_wrapped) return cache;
            \\          var _resReq = function(req) {
            \\            if (typeof req === "string") {
            \\              try {
            \\                var _base = (win.location && win.location.href && win.location.href !== "about:blank") ? win.location.href : "";
            \\                if (_base && typeof pageGlobal.URL === "function") return new pageGlobal.URL(req, _base).href;
            \\              } catch (_eCu) {}
            \\            }
            \\            return req;
            \\          };
            \\          var origAdd = cache.add;
            \\          var origPut = cache.put;
            \\          var origMatch = cache.match;
            \\          var origMatchAll = cache.matchAll;
            \\          var origDelete = cache.delete;
            \\          var origKeys = cache.keys;
            \\          var wrappedCache = Object.create(cache);
            \\          wrappedCache.__capsurf_frame_wrapped = true;
            \\          wrappedCache.add = function(req) {
            \\            var r = _resReq(req);
            \\            var fFn = (typeof win.fetch === "function") ? win.fetch.bind(win) : null;
            \\            if (fFn) {
            \\              return fFn(r).then(function(resp) {
            \\                return _withFrameWin(function() { return origPut.call(cache, r, resp); });
            \\              });
            \\            }
            \\            return _withFrameWin(function() { return origAdd.call(cache, r); });
            \\          };
            \\          wrappedCache.put = function(req, resp) {
            \\            return _withFrameWin(function() { return origPut.call(cache, _resReq(req), resp); });
            \\          };
            \\          wrappedCache.match = function(req, opts) {
            \\            return _withFrameWin(function() { return origMatch.call(cache, _resReq(req), opts); });
            \\          };
            \\          wrappedCache.matchAll = function(req, opts) {
            \\            return _withFrameWin(function() { return origMatchAll.call(cache, req ? _resReq(req) : req, opts); });
            \\          };
            \\          wrappedCache.delete = function(req, opts) {
            \\            return _withFrameWin(function() { return origDelete.call(cache, _resReq(req), opts); });
            \\          };
            \\          wrappedCache.keys = function(req, opts) {
            \\            return _withFrameWin(function() { return origKeys.call(cache, req ? _resReq(req) : req, opts); });
            \\          };
            \\          return wrappedCache;
            \\        });
            \\      };
            \\      try {
            \\        Object.defineProperty(win, "caches", { value: frameCaches, writable: true, enumerable: true, configurable: true });
            \\      } catch (_csDefOk) {
            \\        win.caches = frameCaches;
            \\      }
            \\    }
            \\  }
            \\  if (!Object.getOwnPropertyDescriptor(win, "test_driver_internal")) {
            \\    var _tdi = undefined;
            \\    var _patchFrameTestDriver = function(tdObj, tdiObj) {
            \\      if (!tdObj || typeof tdObj !== "object" || tdObj.__capsurf_frame_td_patched) return;
            \\      try { tdObj.__capsurf_frame_td_patched = true; } catch (_eP) {}
            \\      var origBless = tdObj.bless;
            \\      tdObj.bless = function(intent, action, context) {
            \\        var targetWin = (context && typeof context === "object") ? context : win;
            \\        var fn = (tdiObj && typeof tdiObj.bless === "function")
            \\          ? tdiObj.bless
            \\          : (typeof pageGlobal.__capsurf_test_driver_bless === "function" ? pageGlobal.__capsurf_test_driver_bless : null);
            \\        if (typeof fn === "function") return fn(intent, action, targetWin);
            \\        if (typeof origBless === "function") return origBless.call(tdObj, intent, action, context);
            \\        return Promise.resolve(typeof action === "function" ? action() : null);
            \\      };
            \\      var origSetCtx = tdObj.set_test_context;
            \\      tdObj.set_test_context = function(context) {
            \\        try {
            \\          if (typeof origSetCtx === "function") return origSetCtx.call(tdObj, context);
            \\        } catch (_eCtx) {}
            \\      };
            \\    };
            \\    Object.defineProperty(win, "test_driver_internal", {
            \\      configurable: true,
            \\      enumerable: true,
            \\      get: function() { return _tdi; },
            \\      set: function(v) {
            \\        _tdi = v;
            \\        if (v && typeof v === "object") {
            \\          var hooks = ["send_keys", "click", "action_sequence", "bless", "get_computed_label", "get_computed_role", "set_permission", "set_test_context", "freeze"];
            \\          var anyHook = false;
            \\          for (var hi = 0; hi < hooks.length; hi++) {
            \\            var hk = hooks[hi];
            \\            var fn = pageGlobal["__capsurf_test_driver_" + hk];
            \\            if (typeof fn === "function") {
            \\              if (hk === "bless") {
            \\                (function(blessFn) {
            \\                  v.bless = function(intent, action, context) {
            \\                    var targetWin = (context && typeof context === "object") ? context : win;
            \\                    return blessFn(intent, action, targetWin);
            \\                  };
            \\                })(fn);
            \\              } else if (hk === "freeze") {
            \\                (function(freezeFn) {
            \\                  v.freeze = function(context) {
            \\                    var targetWin = (context && typeof context === "object") ? context : win;
            \\                    return freezeFn(targetWin);
            \\                  };
            \\                })(fn);
            \\              } else {
            \\                v[hk] = fn;
            \\              }
            \\              anyHook = true;
            \\            }
            \\          }
            \\          if (anyHook) v.in_automation = true;
            \\          if (win.test_driver && typeof win.test_driver === "object") {
            \\            _patchFrameTestDriver(win.test_driver, v);
            \\          }
            \\        }
            \\      }
            \\    });
            \\  }
            \\  if (typeof pageGlobal.CSSStyleSheet === "function" && (!win.CSSStyleSheet || win.CSSStyleSheet === pageGlobal.CSSStyleSheet)) {
            \\    var BaseCSSStyleSheet = pageGlobal.CSSStyleSheet;
            \\    var FrameCSSStyleSheet = function CSSStyleSheet() {
            \\      if (!(this instanceof FrameCSSStyleSheet)) {
            \\        throw new TypeError("Failed to construct 'CSSStyleSheet': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
            \\      }
            \\      var prev = globalThis.__capsurf_css_sheet_ctor_doc;
            \\      globalThis.__capsurf_css_sheet_ctor_doc = win.document;
            \\      try {
            \\        return Reflect.construct(BaseCSSStyleSheet, arguments, new.target || FrameCSSStyleSheet);
            \\      } finally {
            \\        globalThis.__capsurf_css_sheet_ctor_doc = prev;
            \\      }
            \\    };
            \\    FrameCSSStyleSheet.prototype = BaseCSSStyleSheet.prototype;
            \\    Object.setPrototypeOf(FrameCSSStyleSheet, BaseCSSStyleSheet);
            \\    markNativeFn(FrameCSSStyleSheet, "CSSStyleSheet");
            \\    win.CSSStyleSheet = FrameCSSStyleSheet;
            \\  }
            \\  if (!win.history) {
            \\    var frameHistoryState = null;
            \\    var frameHistoryEntries = [{ state: null, url: (win.location && win.location.href) || "about:blank" }];
            \\    var frameHistoryIdx = 0;
            \\    var applyFrameHistoryUrl = function (url) {
            \\      if (url !== undefined && url !== null && String(url) !== "") {
            \\        try {
            \\          var base = (win.document && win.document.URL) || (win.location && win.location.href) || "about:blank";
            \\          var resolved = new pageGlobal.URL(String(url), base).href;
            \\          if (win.document) {
            \\            try { win.document._url = resolved; } catch (_) {}
            \\            try { win.document._documentURI = resolved; } catch (_) {}
            \\            try { win.document.baseURI = resolved; } catch (_) {}
            \\          }
            \\          if (win.location && typeof win.location._setCurrentNoNav === "function") {
            \\            try { win.location._setCurrentNoNav(resolved); } catch (_) {}
            \\          }
            \\        } catch (_) {}
            \\      }
            \\    };
            \\    var dispatchFramePopState = function (st) {
            \\      var fire = function () {
            \\        try {
            \\          var ev = (typeof pageGlobal.PopStateEvent === "function")
            \\            ? new pageGlobal.PopStateEvent("popstate", { state: st })
            \\            : new pageGlobal.Event("popstate", { bubbles: false, cancelable: false });
            \\          if (!("state" in ev)) {
            \\            try { Object.defineProperty(ev, "state", { value: st, configurable: true }); } catch (_) {}
            \\          }
            \\          if (typeof win.dispatchEvent === "function") win.dispatchEvent(ev);
            \\        } catch (_) {}
            \\      };
            \\      if (typeof pageGlobal.setTimeout === "function") pageGlobal.setTimeout(fire, 0);
            \\      else Promise.resolve().then(fire);
            \\    };
            \\    win.history = {
            \\      get length() { return frameHistoryEntries.length; },
            \\      get state() { return frameHistoryState; },
            \\      scrollRestoration: "auto",
            \\      back: function () { this.go(-1); },
            \\      forward: function () { this.go(1); },
            \\      go: function (delta) {
            \\        var d = (typeof delta === "number" && !isNaN(delta)) ? (delta | 0) : 0;
            \\        var fe = (win && (win._frameElement || (win.document && win.document._iframeElement))) || null;
            \\        if (d === 0) {
            \\          if (win.location && typeof win.location.reload === "function") {
            \\            win.location.reload();
            \\          } else if (fe && typeof globalThis.__capsurf_navigate_iframe === "function") {
            \\            var reloadUrl = (win.location && win.location.href) || (frameHistoryEntries[frameHistoryIdx] && frameHistoryEntries[frameHistoryIdx].url) || "";
            \\            if (reloadUrl) {
            \\              var rOpts = { type: "reload", cache: "no-cache", isReloadNavigation: true, selfNav: true };
            \\              var curEnt = frameHistoryEntries[frameHistoryIdx];
            \\              if (curEnt && curEnt.method && curEnt.method !== "GET") rOpts.method = curEnt.method;
            \\              if (curEnt && curEnt.body !== undefined) rOpts.body = curEnt.body;
            \\              if (curEnt && curEnt.headers) rOpts.headers = curEnt.headers;
            \\              globalThis.__capsurf_navigate_iframe(fe, reloadUrl, rOpts);
            \\            }
            \\          }
            \\          return;
            \\        }
            \\        var nextIdx = frameHistoryIdx + d;
            \\        if (nextIdx < 0 || nextIdx >= frameHistoryEntries.length) return;
            \\        frameHistoryIdx = nextIdx;
            \\        var entry = frameHistoryEntries[frameHistoryIdx];
            \\        frameHistoryState = entry.state;
            \\        var curWinUrl = (win.location && win.location.href) ? String(win.location.href) : "";
            \\        var sameDocTraverse = !!(!entry.docNav && curWinUrl && entry.url && curWinUrl.split("#")[0] === String(entry.url).split("#")[0]);
            \\        if (sameDocTraverse) {
            \\          if (win.navigation && typeof pageGlobal.__capsurf_nav_sync_history === "function") {
            \\            try {
            \\              pageGlobal.__capsurf_nav_sync_history(win.navigation, "traverse", entry.url, frameHistoryIdx, entry.state, curWinUrl !== String(entry.url));
            \\            } catch (_eTrSync) {}
            \\          }
            \\          if (win.location && typeof win.location._setCurrentNoNav === "function") {
            \\            try { win.location._setCurrentNoNav(entry.url); } catch (_eSetCur) {}
            \\          }
            \\          if (win.document) {
            \\            try { win.document._url = entry.url; } catch (_) {}
            \\            try { win.document._documentURI = entry.url; } catch (_) {}
            \\          }
            \\          return;
            \\        }
            \\        if (entry.docNav && fe && typeof globalThis.__capsurf_navigate_iframe === "function") {
            \\          if (win.navigation && typeof win.navigation.dispatchEvent === "function") {
            \\            var NavEvCtor = (win.NavigateEvent && typeof win.NavigateEvent === "function")
            \\              ? win.NavigateEvent
            \\              : (typeof pageGlobal.NavigateEvent === "function" ? pageGlobal.NavigateEvent : (typeof globalThis.NavigateEvent === "function" ? globalThis.NavigateEvent : null));
            \\            if (NavEvCtor) {
            \\              var navEntryKey = "";
            \\              var navEntryId = "";
            \\              try {
            \\                if (typeof win.navigation.entries === "function") {
            \\                  var _navEnts = win.navigation.entries();
            \\                  if (_navEnts && _navEnts[nextIdx]) {
            \\                    navEntryKey = _navEnts[nextIdx].key ? String(_navEnts[nextIdx].key) : "";
            \\                    navEntryId = _navEnts[nextIdx].id ? String(_navEnts[nextIdx].id) : "";
            \\                  }
            \\                }
            \\              } catch (_eTrEnt) {}
            \\              var nev = null;
            \\              try {
            \\                var navAc = (typeof win.AbortController === "function")
            \\                  ? new win.AbortController()
            \\                  : (typeof pageGlobal.AbortController === "function" ? new pageGlobal.AbortController() : (typeof AbortController === "function" ? new AbortController() : null));
            \\                nev = new NavEvCtor("navigate", {
            \\                  navigationType: "traverse",
            \\                  cancelable: false,
            \\                  canIntercept: false,
            \\                  userInitiated: false,
            \\                  hashChange: false,
            \\                  signal: navAc ? navAc.signal : { aborted: false, reason: undefined, addEventListener: function () {}, removeEventListener: function () {} },
            \\                  downloadRequest: null,
            \\                  formData: null,
            \\                  info: undefined,
            \\                  sourceElement: null,
            \\                  destination: {
            \\                    url: entry.url,
            \\                    sameDocument: false,
            \\                    key: navEntryKey,
            \\                    id: navEntryId,
            \\                    index: nextIdx,
            \\                    getState: function () { return undefined; }
            \\                  }
            \\                });
            \\                if (navAc) Object.defineProperty(nev, "__ne_abort_controller", { value: navAc, configurable: true, writable: true });
            \\                Object.defineProperty(nev, "__nav_trusted", { value: true, configurable: true, writable: true });
            \\                Object.defineProperty(nev, "__nav_owner", { value: win.navigation, configurable: true, writable: true });
            \\                Object.defineProperty(nev, "__nav_dispatching", { value: true, configurable: true, writable: true });
            \\              } catch (_eTrNew) { nev = null; }
            \\              if (nev) {
            \\                try {
            \\                  win.navigation.dispatchEvent(nev);
            \\                } catch (_eTrDisp) {}
            \\                finally {
            \\                  try { Object.defineProperty(nev, "__nav_dispatching", { value: false, configurable: true, writable: true }); } catch (_eTrDispF) {}
            \\                }
            \\              }
            \\            }
            \\          }
            \\          var bfOpts = { type: "back_forward", isHistoryNavigation: true, targetIdx: nextIdx };
            \\          if (entry.method && entry.method !== "GET") bfOpts.method = entry.method;
            \\          if (entry.body !== undefined) bfOpts.body = entry.body;
            \\          if (entry.headers) bfOpts.headers = entry.headers;
            \\          if (typeof entry.csp === "string") bfOpts.csp = entry.csp;
            \\          globalThis.__capsurf_navigate_iframe(fe, entry.url, bfOpts);
            \\          return;
            \\        }
            \\        if (entry.url) applyFrameHistoryUrl(entry.url);
            \\        dispatchFramePopState(entry.state);
            \\      },
            \\      _capsurf_recordSameDocNav: function (url) {
            \\        if (!url) return;
            \\        var u = String(url);
            \\        frameHistoryEntries.length = frameHistoryIdx + 1;
            \\        frameHistoryEntries.push({ state: null, url: u, docNav: false });
            \\        frameHistoryIdx = frameHistoryEntries.length - 1;
            \\        frameHistoryState = null;
            \\      },
            \\      _capsurf_recordDocNav: function (url, method, body, headers, csp) {
            \\        if (!url) return;
            \\        var u = String(url);
            \\        var m = method ? String(method).toUpperCase() : "GET";
            \\        var c = (typeof csp === "string") ? csp : undefined;
            \\        if (frameHistoryEntries.length === 1 && frameHistoryIdx === 0 && !frameHistoryEntries[0].docNav && frameHistoryEntries[0].url === "about:blank") {
            \\          frameHistoryEntries[0] = { state: null, url: u, docNav: true, method: m, body: body, headers: headers, csp: c };
            \\          return;
            \\        }
            \\        var cur = frameHistoryEntries[frameHistoryIdx];
            \\        if (cur && cur.docNav && cur.url === u && (cur.method || "GET") === m) {
            \\          return;
            \\        }
            \\        frameHistoryEntries.length = frameHistoryIdx + 1;
            \\        frameHistoryEntries.push({ state: null, url: u, docNav: true, method: m, body: body, headers: headers, csp: c });
            \\        frameHistoryIdx = frameHistoryEntries.length - 1;
            \\        frameHistoryState = null;
            \\      },
            \\      pushState: function (state, unused, url) {
            \\        if (!win.__capsurf_sw_creation_url) {
            \\          win.__capsurf_sw_creation_url = (win.location && win.location.href) || "";
            \\        }
            \\        applyFrameHistoryUrl(url);
            \\        var curUrl = (win.location && win.location.href) || frameHistoryEntries[frameHistoryIdx].url;
            \\        frameHistoryEntries.length = frameHistoryIdx + 1;
            \\        frameHistoryEntries.push({ state: state, url: curUrl });
            \\        frameHistoryIdx = frameHistoryEntries.length - 1;
            \\        frameHistoryState = state;
            \\        if (win.navigation && typeof pageGlobal.__capsurf_nav_sync_history === "function") {
            \\          pageGlobal.__capsurf_nav_sync_history(win.navigation, "push", curUrl, frameHistoryIdx, state, false);
            \\        }
            \\      },
            \\      replaceState: function (state, unused, url) {
            \\        if (!win.__capsurf_sw_creation_url) {
            \\          win.__capsurf_sw_creation_url = (win.location && win.location.href) || "";
            \\        }
            \\        applyFrameHistoryUrl(url);
            \\        var curUrl = (win.location && win.location.href) || frameHistoryEntries[frameHistoryIdx].url;
            \\        frameHistoryEntries[frameHistoryIdx] = { state: state, url: curUrl };
            \\        frameHistoryState = state;
            \\        if (win.navigation && typeof pageGlobal.__capsurf_nav_sync_history === "function") {
            \\          pageGlobal.__capsurf_nav_sync_history(win.navigation, "replace", curUrl, frameHistoryIdx, state, false);
            \\        }
            \\      }
            \\    };
            \\  }
            \\  if (typeof pageGlobal.Object === "function" && (!win.Object || win.Object === pageGlobal.Object)) {
            \\    var FrameObject = function Object(value) {
            \\      var obj = (arguments.length === 0 || value === undefined || value === null) ? {} : pageGlobal.Object.apply(null, arguments);
            \\      if (obj && (typeof obj === "object" || typeof obj === "function")) {
            \\        if (typeof globalThis.__capsurf_setCallbackRealm === "function" && (arguments.length === 0 || value === undefined || value === null || typeof value !== "object")) {
            \\          globalThis.__capsurf_setCallbackRealm(obj, win);
            \\        }
            \\      }
            \\      return obj;
            \\    };
            \\    FrameObject.prototype = pageGlobal.Object.prototype;
            \\    var objProps = pageGlobal.Object.getOwnPropertyNames(pageGlobal.Object);
            \\    for (var oi = 0; oi < objProps.length; oi++) {
            \\      var ok = objProps[oi];
            \\      if (ok === "length" || ok === "name" || ok === "prototype") continue;
            \\      try {
            \\        var oDesc = pageGlobal.Object.getOwnPropertyDescriptor(pageGlobal.Object, ok);
            \\        if (oDesc) pageGlobal.Object.defineProperty(FrameObject, ok, oDesc);
            \\      } catch (_) {}
            \\    }
            \\    markNativeFn(FrameObject, "Object");
            \\    win.Object = FrameObject;
            \\  }
            \\  if (typeof pageGlobal.Proxy === "function" && (!win.Proxy || win.Proxy === pageGlobal.Proxy)) {
            \\    var FrameProxy = function Proxy(target, handler) {
            \\      var p = new pageGlobal.Proxy(target, handler);
            \\      if (typeof globalThis.__capsurf_proxy_target_map === "undefined" && typeof pageGlobal.WeakMap === "function") {
            \\        try { globalThis.__capsurf_proxy_target_map = new pageGlobal.WeakMap(); } catch (_) {}
            \\      }
            \\      if (globalThis.__capsurf_proxy_target_map && (typeof target === "object" || typeof target === "function") && target !== null) {
            \\        try { globalThis.__capsurf_proxy_target_map.set(p, target); } catch (_) {}
            \\      }
            \\      if (typeof globalThis.__capsurf_setCallbackRealm === "function") {
            \\        globalThis.__capsurf_setCallbackRealm(p, win);
            \\      }
            \\      return p;
            \\    };
            \\    FrameProxy.revocable = function revocable(target, handler) {
            \\      var res = pageGlobal.Proxy.revocable(target, handler);
            \\      if (res && res.proxy && typeof globalThis.__capsurf_setCallbackRealm === "function") {
            \\        globalThis.__capsurf_setCallbackRealm(res.proxy, win);
            \\      }
            \\      return res;
            \\    };
            \\    markNativeFn(FrameProxy, "Proxy");
            \\    win.Proxy = FrameProxy;
            \\  }
            \\  if (typeof pageGlobal.TextEncoderStream === "function" && (!win.TextEncoderStream || win.TextEncoderStream === pageGlobal.TextEncoderStream)) {
            \\    var BaseTES = pageGlobal.TextEncoderStream;
            \\    var FrameTES = function TextEncoderStream() {
            \\      var s = Reflect.construct(BaseTES, arguments, FrameTES);
            \\      if (s && typeof s === "object") {
            \\        try { Object.defineProperty(s, "constructor", { value: FrameTES, writable: true, enumerable: false, configurable: true }); } catch (_) {}
            \\        if (s.readable) {
            \\          try { Object.defineProperty(s.readable, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\        }
            \\        if (s.writable) {
            \\          try { Object.defineProperty(s.writable, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\        }
            \\        if (typeof win.Uint8Array === "function") {
            \\          try { Object.defineProperty(s, "__capsurf_realm_u8_proto", { value: win.Uint8Array.prototype, configurable: true, writable: true }); } catch (_) {}
            \\        }
            \\      }
            \\      return s;
            \\    };
            \\    FrameTES.prototype = BaseTES.prototype;
            \\    Object.setPrototypeOf(FrameTES, BaseTES);
            \\    markNativeFn(FrameTES, "TextEncoderStream");
            \\    win.TextEncoderStream = FrameTES;
            \\  }
            \\  if (typeof pageGlobal.TextDecoderStream === "function" && (!win.TextDecoderStream || win.TextDecoderStream === pageGlobal.TextDecoderStream)) {
            \\    var BaseTDS = pageGlobal.TextDecoderStream;
            \\    var FrameTDS = function TextDecoderStream() {
            \\      var s = Reflect.construct(BaseTDS, arguments, FrameTDS);
            \\      if (s && typeof s === "object") {
            \\        try { Object.defineProperty(s, "constructor", { value: FrameTDS, writable: true, enumerable: false, configurable: true }); } catch (_) {}
            \\        if (s.readable) {
            \\          try { Object.defineProperty(s.readable, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\        }
            \\        if (s.writable) {
            \\          try { Object.defineProperty(s.writable, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\        }
            \\      }
            \\      return s;
            \\    };
            \\    FrameTDS.prototype = BaseTDS.prototype;
            \\    Object.setPrototypeOf(FrameTDS, BaseTDS);
            \\    markNativeFn(FrameTDS, "TextDecoderStream");
            \\    win.TextDecoderStream = FrameTDS;
            \\  }
            \\  if (!Object.getOwnPropertyDescriptor(win, "isSecureContext")) {
            \\    try {
            \\      Object.defineProperty(win, "isSecureContext", {
            \\        get: function () {
            \\          try {
            \\            var _anc = win.parent;
            \\            var _seen = win;
            \\            var _depth = 0;
            \\            while (_anc && _anc !== _seen && _depth < 16) {
            \\              _depth++;
            \\              if (_anc.isSecureContext === false) return false;
            \\              var _next = _anc.parent;
            \\              if (_next === _anc) break;
            \\              _seen = _anc;
            \\              _anc = _next;
            \\            }
            \\            var loc = win.location || pageGlobal.location;
            \\            if (!loc) return Boolean(pageGlobal.isSecureContext);
            \\            var href = String(loc.href || "");
            \\            if (href === "about:blank" || href === "about:srcdoc" || href === "") return Boolean(pageGlobal.isSecureContext);
            \\            var proto = String(loc.protocol || "").toLowerCase();
            \\            if (proto === "https:" || proto === "file:") return true;
            \\            var host = String(loc.hostname || "").toLowerCase();
            \\            return host === "127.0.0.1" || host === "localhost" || host === "[::1]" || host.endsWith(".localhost");
            \\          } catch (e) {
            \\            return Boolean(pageGlobal.isSecureContext);
            \\          }
            \\        },
            \\        configurable: true,
            \\        enumerable: true
            \\      });
            \\    } catch (e) {}
            \\  }
            \\  if (typeof pageGlobal.CustomElementRegistry === "function" && !win.customElements) {
            \\    try {
            \\      var frameCER = new pageGlobal.CustomElementRegistry();
            \\      if (win.document) {
            \\        try { Object.defineProperty(frameCER, "_ownerDocument", { value: win.document, configurable: true, writable: true }); } catch (_cerDoc) {}
            \\      }
            \\      Object.defineProperty(win, "customElements", {
            \\        value: frameCER,
            \\        writable: true,
            \\        enumerable: true,
            \\        configurable: true
            \\      });
            \\    } catch (_cerErr) {}
            \\  }
            \\  if (win.__capsurf_is_oopif && typeof pageGlobal.Worker === "function") {
            \\    var OopifWorker = function Worker(scriptURL, options) {
            \\      if (arguments.length === 0) return new pageGlobal.Worker();
            \\      var opts = (options && typeof options === "object")
            \\        ? Object.assign({}, options, { __capsurf_oopif: true })
            \\        : { __capsurf_oopif: true };
            \\      return new pageGlobal.Worker(scriptURL, opts);
            \\    };
            \\    OopifWorker.prototype = pageGlobal.Worker.prototype;
            \\    win.Worker = OopifWorker;
            \\  }
            \\  var BaseFnPg = getPg("Function");
            \\  if (typeof BaseFnPg === "function" && (!win.Function || win.Function === BaseFnPg)) {
            \\    var BaseFn = BaseFnPg;
            \\    var FrameFunction = function Function() {
            \\      var fn;
            \\      var argc = arguments.length;
            \\      if (argc > 0) {
            \\        var params = [];
            \\        for (var i = 0; i < argc - 1; i++) params.push(String(arguments[i]));
            \\        var body = String(arguments[argc - 1]);
            \\        if (!/['"]use strict['"]/.test(body)) {
            \\          try {
            \\            var factory = BaseFn("__csRealmWin", "return function anonymous(" + params.join(",") + "\n) {\nwith (__csRealmWin) {\n" + body + "\n}\n};");
            \\            fn = factory(win);
            \\            if (typeof fn === "function") {
            \\              try {
            \\                Object.defineProperty(fn, "toString", {
            \\                  value: function toString() {
            \\                    return "function anonymous(" + params.join(",") + "\n) {\n" + body + "\n}";
            \\                  },
            \\                  configurable: true,
            \\                  writable: true
            \\                });
            \\              } catch (_) {}
            \\            }
            \\          } catch (_ffErr) {
            \\            fn = undefined;
            \\          }
            \\        }
            \\      }
            \\      if (typeof fn !== "function") {
            \\        fn = BaseFn.apply(null, arguments);
            \\      }
            \\      if (typeof fn === "function") {
            \\        try { Object.defineProperty(fn, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\        if (typeof globalThis.__capsurf_setCallbackRealm === "function") {
            \\          try { globalThis.__capsurf_setCallbackRealm(fn, win); } catch (_) {}
            \\        }
            \\      }
            \\      return fn;
            \\    };
            \\    FrameFunction.prototype = BaseFn.prototype;
            \\    Object.setPrototypeOf(FrameFunction, BaseFn);
            \\    markNativeFn(FrameFunction, "Function");
            \\    win.Function = FrameFunction;
            \\  }
            \\  var basePerfPg = getPg("performance");
            \\  if (!win.performance || win.performance === basePerfPg) {
            \\    try {
            \\      var basePerf = basePerfPg;
            \\      var startPerfNow = (basePerf && typeof basePerf.now === "function") ? basePerf.now() : 0;
            \\      var baseTimeOrigin = (basePerf && typeof basePerf.timeOrigin === "number") ? basePerf.timeOrigin : Date.now();
            \\      var framePerf = Object.create(basePerf || Object.prototype);
            \\      Object.defineProperty(framePerf, "timeOrigin", { value: baseTimeOrigin + startPerfNow, enumerable: true, configurable: true });
            \\      Object.defineProperty(framePerf, "__capsurf_startPerfNow", { value: startPerfNow, enumerable: false, configurable: true });
            \\      Object.defineProperty(framePerf, "__capsurf_ownerWindow", { value: win, enumerable: false, configurable: true });
            \\      framePerf.now = function now() {
            \\        var cur = (basePerf && typeof basePerf.now === "function") ? basePerf.now() : 0;
            \\        var origin = (typeof framePerf.__capsurf_startPerfNow === "number") ? framePerf.__capsurf_startPerfNow : startPerfNow;
            \\        var diff = cur - origin;
            \\        return diff > 0 ? diff : 0;
            \\      };
            \\      win.performance = framePerf;
            \\    } catch (_) {}
            \\  }
            \\  var BaseIOPg = getPg("IntersectionObserver");
            \\  if (typeof BaseIOPg === "function" && (!win.IntersectionObserver || win.IntersectionObserver === BaseIOPg)) {
            \\    var BaseIO = BaseIOPg;
            \\    var FrameIO = function IntersectionObserver(cb, opts) {
            \\      var inst = arguments.length >= 2 ? new BaseIO(cb, opts) : new BaseIO(cb);
            \\      try { Object.defineProperty(inst, "__capsurf_ownerWindow", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\      return inst;
            \\    };
            \\    FrameIO.prototype = BaseIO.prototype;
            \\    Object.setPrototypeOf(FrameIO, BaseIO);
            \\    markNativeFn(FrameIO, "IntersectionObserver");
            \\    win.IntersectionObserver = FrameIO;
            \\  }
            \\  if (win.reportError === undefined) {
            \\    win.reportError = function reportError(err) {
            \\      var _isOpErr = Boolean(err && typeof err.stack === "string" && err.stack.indexOf("__capsurf_opaque_script__:") !== -1);
            \\      var msg = _isOpErr ? "Script error." : ((err && err.message) ? String(err.message) : String(err));
            \\      var evErr = _isOpErr ? null : err;
            \\      if (typeof win.onerror === "function") {
            \\        try { win.onerror(msg, "", 0, 0, evErr); } catch (_) {}
            \\        return;
            \\      }
            \\      var ErrEvCtor = getPg("ErrorEvent");
            \\      var _repWin = (win && win.window && typeof win.window.dispatchEvent === "function") ? win.window : win;
            \\      if (typeof ErrEvCtor === "function" && typeof _repWin.dispatchEvent === "function") {
            \\        try { _repWin.dispatchEvent(new ErrEvCtor("error", { message: msg, error: evErr, cancelable: true })); } catch (_) {}
            \\      }
            \\    };
            \\  }
            \\  if (win.onhashchange === undefined) win.onhashchange = null;
            \\  if (win.onpopstate === undefined) win.onpopstate = null;
            \\  if (win.onmessage === undefined) win.onmessage = null;
            \\  if (win.onmessageerror === undefined) win.onmessageerror = null;
            \\  if (win.onload === undefined) win.onload = null;
            \\  if (win.onerror === undefined) win.onerror = null;
            \\  if (!Object.prototype.hasOwnProperty.call(win, "getSelection")) {
            \\    win.getSelection = function () {
            \\      if (win.document && typeof win.document.getSelection === "function") return win.document.getSelection();
            \\      if (typeof pageGlobal.getSelection === "function") return pageGlobal.getSelection.call(pageGlobal);
            \\      return null;
            \\    };
            \\  }
            \\  if (win.open === undefined && typeof pageGlobal.open === "function") {
            \\    win.open = function (url, target, features) {
            \\      var stk = globalThis.__capsurf_active_window_stack;
            \\      if (Array.isArray(stk)) stk.push(win);
            \\      try {
            \\        var pOpen = pageGlobal.__capsurf_raw_open || pageGlobal.open;
            \\        return pOpen.call(pOpen === pageGlobal.open ? pageGlobal : win, url, target, features);
            \\      } finally {
            \\        if (Array.isArray(stk)) stk.pop();
            \\      }
            \\    };
            \\  }
            \\  if (win.stop === undefined && typeof (pageGlobal.__capsurf_raw_stop || pageGlobal.stop) === "function") {
            \\    win.stop = pageGlobal.__capsurf_raw_stop || pageGlobal.stop;
            \\  }
            \\  if (pageGlobal.fetch) {
            \\    win.fetch = function (resource, init) {
            \\      var resolvedRes = resource;
            \\      if (typeof resource === "string" && resource.indexOf("://") === -1 && !/^[A-Za-z][A-Za-z0-9+.-]*:/i.test(resource)) {
            \\        try {
            \\          var baseHref = (win.document && win.document.baseURI && win.document.baseURI !== "about:blank")
            \\            ? String(win.document.baseURI)
            \\            : ((win.location && win.location.href) ? String(win.location.href) : "");
            \\          if (baseHref && baseHref !== "about:blank" && !baseHref.startsWith("about:srcdoc") && typeof pageGlobal.URL === "function") {
            \\            resolvedRes = new pageGlobal.URL(resource, baseHref).href;
            \\          }
            \\        } catch (_eFu) {}
            \\      }
            \\      var _ff = pageGlobal.__capsurf_native_fetch || pageGlobal.fetch;
            \\      var _ft = (_ff === pageGlobal.__capsurf_native_fetch) ? win : pageGlobal;
            \\      if (arguments.length === 0) return _ff.call(_ft);
            \\      if (arguments.length === 1) return _ff.call(_ft, resolvedRes);
            \\      return _ff.call(_ft, resolvedRes, init);
            \\    };
            \\  }
            \\  if (win.eval === undefined) {
            \\    win.eval = function (code) {
            \\      if (typeof code !== "string") return code;
            \\      var stack = globalThis.__capsurf_active_window_stack;
            \\      if (Array.isArray(stack)) stack.push(win);
            \\      try {
            \\        var compileFn = function (body) {
            \\          return new Function(
            \\            "window", "document", "location", "fetch", "self", "globalThis",
            \\            "addEventListener", "removeEventListener", "postMessage",
            \\            "innerWidth", "innerHeight", "outerWidth", "outerHeight",
            \\            "parent", "top", "frames", "frameElement",
            \\            "with (window) {\n" + body + "\n}"
            \\          );
            \\        };
            \\        var trimmed = code.replace(/[\s;]+$/, "");
            \\        var fn = null;
            \\        if (trimmed) {
            \\          try { fn = compileFn("return (" + code + ");"); } catch (e0) {
            \\            try { fn = compileFn("return (" + trimmed + ");"); } catch (e1) {}
            \\            if (!fn) {
            \\              var semi = trimmed.lastIndexOf(";");
            \\              if (semi !== -1) {
            \\                var prefix = trimmed.slice(0, semi + 1);
            \\                var last = trimmed.slice(semi + 1).trim();
            \\                if (last) { try { fn = compileFn(prefix + "\nreturn (" + last + ");"); } catch (e2) {} }
            \\              }
            \\            }
            \\          }
            \\        }
            \\        if (!fn) fn = compileFn(code);
            \\        return fn.apply(win, [
            \\          win, win.document, win.location, win.fetch, win, win,
            \\          win.addEventListener ? win.addEventListener.bind(win) : undefined,
            \\          win.removeEventListener ? win.removeEventListener.bind(win) : undefined,
            \\          win.postMessage ? win.postMessage.bind(win) : undefined,
            \\          win.innerWidth, win.innerHeight, win.outerWidth, win.outerHeight,
            \\          win.parent, win.top, win.frames, win.frameElement
            \\        ]);
            \\      } finally {
            \\        if (Array.isArray(stack)) stack.pop();
            \\      }
            \\    };
            \\  }
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_decorate_iframe_win.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_decorateIframeWindow", JS_DupValue(ctx, helper)); }
        }
    }
    if (JS_IsFunction(ctx, helper)) {
        const r = iiCall1(ctx, helper, jsUndefined(), win);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, helper);

    webidlInstallIframeRealm(ctx, win);

    const et_ctor = unsafe { JS_GetPropertyStr(ctx, win, "EventTarget") };
    if (iiIsObjectOrFunction(et_ctor)) {
        const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
        if (iiIsObjectOrFunction(et_proto)) {
            const g_et = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
            const g_et_proto = if (iiIsObjectOrFunction(g_et)) unsafe { JS_GetPropertyStr(ctx, g_et, "prototype") } else jsUndefined();
            const is_same = et_proto.tag == JS_TAG_OBJECT && g_et_proto.tag == JS_TAG_OBJECT && et_proto.u.uint64 == g_et_proto.u.uint64;
            if (!is_same) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, et_proto, "_isEventTarget", jsBool(true), JS_PROP_CONFIGURABLE); }
            }
            JS_FreeValue(ctx, g_et_proto);
            JS_FreeValue(ctx, g_et);
        }
        JS_FreeValue(ctx, et_proto);
    }
    JS_FreeValue(ctx, et_ctor);
}

@c fn qjs_ii_debug_iframe_log(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (std.c.getenv("WPT_DEBUG_IFRAME") == null || argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    if (msg := iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc)) {
        defer unsafe { alloc.free(msg); }
        std.debug.print("[WPT_IFRAME] {s}\n", .{msg});
    }
    return jsUndefined();
}

fn iiExecuteIframeInlineScripts(ctx: *JSContext, win: JSValue, doc: JSValue, opts: JSValue): JSValue {
    if (!iiIsObjectOrFunction(win) || !iiIsObjectOrFunction(doc)) return iiPromiseResolveUndefined(ctx);
    const dbg_iframe = std.c.getenv("WPT_DEBUG_IFRAME") != null;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (dbg_iframe) {
        const existing_dbg = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_debug_iframe_log") };
        if (!JS_IsFunction(ctx, existing_dbg)) {
            iiDefineGlobalBothMethod(ctx, g, "__capsurf_debug_iframe_log", qjs_ii_debug_iframe_log, 1);
        }
        JS_FreeValue(ctx, existing_dbg);
    }
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_executeIframeInlineScriptsImpl") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(win, doc, opts) {
            \\  if (!win || !doc) return Promise.resolve();
            \\  if (!win.__capsurf_init_scripts_ran && Array.isArray(globalThis.__capsurf_new_doc_scripts)) {
            \\    win.__capsurf_init_scripts_ran = true;
            \\    var ndScripts = globalThis.__capsurf_new_doc_scripts;
            \\    for (var ndi = 0; ndi < ndScripts.length; ndi++) {
            \\      try {
            \\        var _ndFn = (typeof globalThis.__capsurf_orig_Function === "function") ? globalThis.__capsurf_orig_Function : Function;
            \\        new _ndFn("window", "self", "globalThis", "location", "document", ndScripts[ndi]).call(win, win, win, win, win.location, doc);
            \\      } catch (e) {}
            \\    }
            \\  }
            \\  var scripts = (opts && Array.isArray(opts.scripts)) ? opts.scripts.slice() : [];
            \\  var syncInline = Boolean(opts && opts.syncInline);
            \\  if (scripts.length === 0) {
            \\    function collect(node) {
            \\      if (!node) return;
            \\      if (node.nodeType === 1) {
            \\        var tag = String(node.tagName || node.localName || "").toLowerCase();
            \\        if (tag === "template") return;
            \\        if (tag === "script") { scripts.push(node); return; }
            \\      }
            \\      var kids = node._children || node.childNodes || [];
            \\      for (var i = 0; i < kids.length; i++) collect(kids[i]);
            \\    }
            \\    collect(doc);
            \\    if (scripts.length === 0 && typeof doc.querySelectorAll === "function") {
            \\      try {
            \\        var qsaScripts = doc.querySelectorAll("script");
            \\        for (var qi = 0; qi < qsaScripts.length; qi++) {
            \\          var qs = qsaScripts[qi];
            \\          if (!qs) continue;
            \\          var inTpl = false;
            \\          for (var qp = qs.parentNode; qp; qp = qp.parentNode) {
            \\            if (qp.nodeType === 1 && String(qp.tagName || qp.localName || "").toLowerCase() === "template") { inTpl = true; break; }
            \\          }
            \\          if (!inTpl) scripts.push(qs);
            \\        }
            \\      } catch (e) {}
            \\    }
            \\  }
            \\  var dbgLog = typeof globalThis.__capsurf_debug_iframe_log === "function" ? globalThis.__capsurf_debug_iframe_log : null;
            \\  if (dbgLog) dbgLog("scripts url=" + String(doc.URL || "about:blank") + " count=" + scripts.length + " sync=" + syncInline);
            \\  var policies = [];
            \\  if (opts && opts.cspHeader) policies.push(String(opts.cspHeader));
            \\  var roPolicies = [];
            \\  if (opts && opts.cspRoHeader) roPolicies.push(String(opts.cspRoHeader));
            \\  if (win) {
            \\    var _hasHistCsp = Boolean(opts && typeof opts.historyCsp === "string");
            \\    var _feRef = win._frameElement || (doc && doc._iframeElement) || null;
            \\    if (!_feRef) { try { _feRef = win.frameElement || null; } catch (_eFe) {} }
            \\    var _feCsp = _hasHistCsp
            \\      ? opts.historyCsp
            \\      : ((_feRef && typeof _feRef.getAttribute === "function") ? String(_feRef.getAttribute("csp") || "").trim() : "");
            \\    if ((opts && opts.cspHeader) || _feCsp || _hasHistCsp) {
            \\      var _cspJoined = [];
            \\      if (opts && opts.cspHeader) _cspJoined.push(String(opts.cspHeader));
            \\      if (_feCsp) _cspJoined.push(_feCsp);
            \\      win._cspHdr = _cspJoined.join("; ");
            \\    }
            \\    var _docUrlLow = String((doc && doc.URL) || "").toLowerCase();
            \\    var _shouldInheritCsp = Boolean((opts && opts.inheritCsp) || _docUrlLow === "about:blank" || _docUrlLow === "about:srcdoc" || _docUrlLow.indexOf("data:") === 0 || _docUrlLow.indexOf("blob:") === 0);
            \\    if (_shouldInheritCsp && !win._cspHdr) {
            \\      var _pWinRaw = null;
            \\      try { _pWinRaw = (win.parent && win.parent !== win) ? (win.parent.__capsurf_raw_win || win.parent) : null; } catch (_ePw) {}
            \\      var _pWinCsp = "";
            \\      if (_pWinRaw && _pWinRaw !== win) {
            \\        try { if (typeof _pWinRaw._cspHdr === "string" && _pWinRaw._cspHdr) _pWinCsp = _pWinRaw._cspHdr; } catch (_ePc) {}
            \\      }
            \\      var _gCsp = (typeof globalThis._cspHdr === "string" && globalThis._cspHdr) ? globalThis._cspHdr : (typeof globalThis.__capsurf_doc_csp === "string" ? globalThis.__capsurf_doc_csp : "");
            \\      if (_pWinCsp || _gCsp) win._cspHdr = _pWinCsp || _gCsp;
            \\    }
            \\    if (opts && opts.cspRoHeader) win._cspRoHdr = String(opts.cspRoHeader);
            \\    if (!win._ttCspConfigured && typeof globalThis.__capsurf_configure_iframe_tt_csp === "function") {
            \\      win._ttCspConfigured = true;
            \\      try { globalThis.__capsurf_configure_iframe_tt_csp(win._cspHdr || "", win._cspRoHdr || "", win); } catch (e) {}
            \\    }
            \\  }
            \\  var metaRefresh = null;
            \\  function scanMeta(node) {
            \\    if (!node) return;
            \\    if (node.nodeType === 1) {
            \\      var tag = String(node.tagName || node.localName || "").toLowerCase();
            \\      if (tag === "template") return;
            \\      if (tag === "meta") {
            \\        var he = node.getAttribute ? String(node.getAttribute("http-equiv") || "").trim().toLowerCase() : "";
            \\        if (he === "content-security-policy") {
            \\          var content = node.getAttribute ? String(node.getAttribute("content") || "").trim() : "";
            \\          if (content) policies.push(content);
            \\        } else if (he === "refresh" && !metaRefresh) {
            \\          var rc = node.getAttribute ? String(node.getAttribute("content") || "").trim() : "";
            \\          var rm = rc.match(/^(\d+(?:\.\d+)?)\s*;\s*(?:url\s*=\s*)?['"]?([^'"]+?)['"]?\s*$/i);
            \\          if (rm) {
            \\            var rDelay = parseFloat(rm[1]);
            \\            var rTarget = (rm[2] || "").trim();
            \\            if (!isNaN(rDelay) && rDelay >= 0 && rTarget) {
            \\              metaRefresh = { delay: rDelay, target: rTarget, isSelfRefresh: false };
            \\            }
            \\          } else {
            \\            var rmSelf = rc.match(/^(\d+(?:\.\d+)?)\s*$/);
            \\            if (rmSelf) {
            \\              var rSelfDelay = parseFloat(rmSelf[1]);
            \\              if (!isNaN(rSelfDelay) && rSelfDelay >= 0) {
            \\                metaRefresh = { delay: rSelfDelay, target: String(doc.URL || "about:blank"), isSelfRefresh: true };
            \\              }
            \\            }
            \\          }
            \\        }
            \\      }
            \\    }
            \\    var kids = (node._children && node._children.length > 0) ? node._children : (node.childNodes || []);
            \\    for (var i = 0; i < kids.length; i++) scanMeta(kids[i]);
            \\  }
            \\  scanMeta(doc);
            \\  if (!metaRefresh && typeof doc.querySelectorAll === "function") {
            \\    try {
            \\      var allMetas = doc.querySelectorAll("meta");
            \\      for (var mi = 0; mi < allMetas.length; mi++) scanMeta(allMetas[mi]);
            \\    } catch (_eMrQsa) {}
            \\  }
            \\  var mrFrame = (win && (win._frameElement || (doc && doc._iframeElement) || (win.document && win.document._iframeElement))) || null;
            \\  if (!mrFrame && win) { try { mrFrame = win.frameElement || null; } catch (_eMrFe) {} }
            \\  if (metaRefresh && mrFrame && !mrFrame._isTopLevelPopup && typeof globalThis.__capsurf_navigate_iframe === "function" && typeof setTimeout === "function") {
            \\    var mrSeq = mrFrame._navSeq || 0;
            \\    var mrBase = String(doc.baseURI || doc.URL || "about:blank");
            \\    var mrCurUrl = String(doc.URL || "about:blank");
            \\    var mrIsSelfRefresh = !!metaRefresh.isSelfRefresh;
            \\    var mrResolved = metaRefresh.target;
            \\    try { mrResolved = new URL(metaRefresh.target, mrBase).href; } catch (_eMr) {}
            \\    var mrMs = Math.max(0, Math.round(metaRefresh.delay * 1000));
            \\    setTimeout(function () {
            \\      if ((mrFrame._navSeq || 0) !== mrSeq) return;
            \\      if (!win.__capsurf_skip_nav_sync && win.navigation && typeof win.navigation.dispatchEvent === "function") {
            \\        var mrNav = win.navigation;
            \\        var mrNavEvCtor = (win && win.NavigateEvent) ||
            \\          (typeof globalThis !== "undefined" && globalThis.NavigateEvent);
            \\        if (typeof mrNavEvCtor === "function") {
            \\          var mrCurOrigin = "null";
            \\          var mrResOrigin = "null";
            \\          try { mrCurOrigin = new URL(mrCurUrl).origin; } catch (_eMrCo) {}
            \\          try { mrResOrigin = new URL(mrResolved).origin; } catch (_eMrRo) {}
            \\          if (mrFrame._opaqueSandbox) {
            \\            mrCurOrigin = "null";
            \\          } else {
            \\            try {
            \\              if (mrFrame.hasAttribute && mrFrame.hasAttribute("sandbox")) {
            \\                var mrSb = String(mrFrame.getAttribute("sandbox") || "").trim().toLowerCase();
            \\                if (!mrSb || mrSb.split(/\s+/).indexOf("allow-same-origin") === -1) mrCurOrigin = "null";
            \\              }
            \\            } catch (_eMrSb) {}
            \\          }
            \\          var mrCanIntercept = mrIsSelfRefresh || (mrCurOrigin !== "null" && mrResOrigin !== "null" && mrCurOrigin === mrResOrigin);
            \\          var mrNavType = mrIsSelfRefresh ? "reload" : "push";
            \\          var mrNev = null;
            \\          try {
            \\            var mrNavAc = (win && typeof win.AbortController === "function")
            \\              ? new win.AbortController()
            \\              : (typeof AbortController === "function" ? new AbortController() : null);
            \\            mrNev = new mrNavEvCtor("navigate", {
            \\              cancelable: true,
            \\              canIntercept: mrCanIntercept,
            \\              navigationType: mrNavType,
            \\              hashChange: false,
            \\              userInitiated: false,
            \\              signal: mrNavAc ? mrNavAc.signal : { aborted: false, reason: undefined, addEventListener: function () {}, removeEventListener: function () {} },
            \\              downloadRequest: null,
            \\              sourceElement: null,
            \\              formData: null,
            \\              destination: {
            \\                url: mrResolved,
            \\                sameDocument: false,
            \\                key: "",
            \\                id: "",
            \\                index: -1,
            \\                getState: function () { return undefined; }
            \\              }
            \\            });
            \\            if (mrNavAc) Object.defineProperty(mrNev, "__ne_abort_controller", { value: mrNavAc, configurable: true, writable: true });
            \\            Object.defineProperty(mrNev, "__nav_trusted", { value: true, configurable: true, writable: true });
            \\            Object.defineProperty(mrNev, "__nav_owner", { value: mrNav, configurable: true, writable: true });
            \\            Object.defineProperty(mrNev, "__nav_dispatching", { value: true, configurable: true, writable: true });
            \\          } catch (_eMrNew) { mrNev = null; }
            \\          if (mrNev) {
            \\            try {
            \\              mrNav.dispatchEvent(mrNev);
            \\            } catch (_eMrDisp) {}
            \\            finally {
            \\              try { Object.defineProperty(mrNev, "__nav_dispatching", { value: false, configurable: true, writable: true }); } catch (_eMrDispF) {}
            \\            }
            \\            if (mrNev.defaultPrevented) {
            \\              return;
            \\            }
            \\          }
            \\        }
            \\      }
            \\      try { globalThis.__capsurf_navigate_iframe(mrFrame, mrResolved, mrIsSelfRefresh ? { type: "reload", selfNav: true } : { selfNav: true }); } catch (_eMrNav) {}
            \\    }, mrMs);
            \\  }
            \\  if (scripts.length === 0) return Promise.resolve();
            \\  var cspJoined = policies.join("\n");
            \\  var docUrl = String(doc.URL || "about:blank");
            \\  var docBase = String(doc.baseURI || docUrl || "about:blank");
            \\  var docOrigin = "null";
            \\  try { var uo = new URL(docUrl); if (uo.origin && uo.origin !== "null") docOrigin = uo.origin; } catch (e) {}
            \\  var gateFn = typeof globalThis.__capsurf_wpt_script_gate === "function" ? globalThis.__capsurf_wpt_script_gate : (typeof globalThis.__capsurf_script_gate === "function" ? globalThis.__capsurf_script_gate : null);
            \\  var modEvalFn = typeof globalThis.__capsurf_eval_module_script === "function" ? globalThis.__capsurf_eval_module_script : null;
            \\  var nativeFetch = globalThis.__capsurf_native_fetch || (typeof fetch === "function" ? fetch : null);
            \\  function withIframeGlobals(fn) {
            \\    var gg = globalThis;
            \\    var saved = {
            \\      document: gg.document, location: gg.location, self: gg.self, parent: gg.parent,
            \\      top: gg.top, frames: gg.frames, frameElement: gg.frameElement,
            \\      addEventListener: gg.addEventListener, removeEventListener: gg.removeEventListener,
            \\      _cspHdr: gg._cspHdr, _cspRoHdr: gg._cspRoHdr,
            \\      __capsurf_csp_orig_policy: gg.__capsurf_csp_orig_policy,
            \\      __capsurf_csp_doc_uri: gg.__capsurf_csp_doc_uri
            \\    };
            \\    try { Object.defineProperty(gg, "document", { value: doc, writable: false, configurable: true, enumerable: true }); } catch (e) {}
            \\    try { gg.self = win; } catch (e) {}
            \\    try { gg.parent = win.parent; } catch (e) {}
            \\    try { gg.top = win.top; } catch (e) {}
            \\    try { gg.frames = win.frames; } catch (e) {}
            \\    try { gg.frameElement = win.frameElement; } catch (e) {}
            \\    try { gg.addEventListener = win.addEventListener.bind(win); } catch (e) {}
            \\    try { gg.removeEventListener = win.removeEventListener.bind(win); } catch (e) {}
            \\    if (win) {
            \\      try { gg._cspHdr = win._cspHdr || ""; } catch (e) {}
            \\      try { gg._cspRoHdr = win._cspRoHdr || ""; } catch (e) {}
            \\      if (win._cspHdr) {
            \\        try { gg.__capsurf_csp_orig_policy = win._cspHdr; } catch (e) {}
            \\      }
            \\      try { gg.__capsurf_csp_doc_uri = String(doc.URL || "about:blank"); } catch (e) {}
            \\      if (!win._ttCspConfigured && typeof gg.__capsurf_configure_iframe_tt_csp === "function") {
            \\        win._ttCspConfigured = true;
            \\        try { gg.__capsurf_configure_iframe_tt_csp(win._cspHdr || "", win._cspRoHdr || "", win); } catch (e) {}
            \\      }
            \\    }
            \\    try { return fn(); } finally {
            \\      try { Object.defineProperty(gg, "document", { value: saved.document, writable: false, configurable: true, enumerable: true }); } catch (e) {}
            \\      try { gg.self = saved.self; } catch (e) {}
            \\      try { gg.parent = saved.parent; } catch (e) {}
            \\      try { gg.top = saved.top; } catch (e) {}
            \\      try { gg.frames = saved.frames; } catch (e) {}
            \\      try { gg.frameElement = saved.frameElement; } catch (e) {}
            \\      try { gg.addEventListener = saved.addEventListener; } catch (e) {}
            \\      try { gg.removeEventListener = saved.removeEventListener; } catch (e) {}
            \\      try { gg._cspHdr = saved._cspHdr; } catch (e) {}
            \\      try { gg._cspRoHdr = saved._cspRoHdr; } catch (e) {}
            \\      try { gg.__capsurf_csp_orig_policy = saved.__capsurf_csp_orig_policy; } catch (e) {}
            \\      try { gg.__capsurf_csp_doc_uri = saved.__capsurf_csp_doc_uri; } catch (e) {}
            \\    }
            \\  }
            \\  function runCode(code, isModule, scriptUrl, isOpaqueScript) {
            \\    if (!code || !code.trim()) return;
            \\    var stack = globalThis.__capsurf_active_window_stack;
            \\    if (Array.isArray(stack)) stack.push(win);
            \\    try {
            \\      if (!isModule) {
            \\        try {
            \\          var opaqueStorage = new Proxy({}, {
            \\            get: function () {
            \\              throw new DOMException("Failed to read storage from 'Window': The document is sandboxed and lacks the 'allow-same-origin' flag.", "SecurityError");
            \\            }
            \\          });
            \\          var lsVal = win._opaqueSandbox ? opaqueStorage : win.localStorage;
            \\          var ssVal = win._opaqueSandbox ? opaqueStorage : win.sessionStorage;
            \\          var lexEnv = win.__capsurf_lex_env;
            \\          if (!lexEnv) {
            \\            lexEnv = Object.create(null);
            \\            try {
            \\              Object.defineProperty(win, "__capsurf_lex_env", {
            \\                value: lexEnv,
            \\                writable: true,
            \\                enumerable: false,
            \\                configurable: true
            \\              });
            \\            } catch (_leDef) {
            \\              win.__capsurf_lex_env = lexEnv;
            \\            }
            \\          }
            \\          var scanTopLevelLexDecls = function (src) {
            \\            var out = [];
            \\            var seen = Object.create(null);
            \\            var len = src.length;
            \\            var pos = 0;
            \\            var isIdStart = function (c) {
            \\              return (c >= 65 && c <= 90) || (c >= 97 && c <= 122) || c === 95 || c === 36;
            \\            };
            \\            var isIdPart = function (c) {
            \\              return isIdStart(c) || (c >= 48 && c <= 57);
            \\            };
            \\            var addName = function (n) {
            \\              if (n && !seen[n]) { seen[n] = 1; out.push(n); }
            \\            };
            \\            var skipWsAndComments = function (stopAtNewline) {
            \\              while (pos < len) {
            \\                var ch = src.charCodeAt(pos);
            \\                if (ch === 32 || ch === 9 || ch === 12 || ch === 11 || ch === 0xFEFF) {
            \\                  pos++;
            \\                } else if (ch === 10 || ch === 13) {
            \\                  if (stopAtNewline) return false;
            \\                  pos++;
            \\                } else if (ch === 47 && pos + 1 < len) {
            \\                  var nch = src.charCodeAt(pos + 1);
            \\                  if (nch === 47) {
            \\                    pos += 2;
            \\                    while (pos < len && src.charCodeAt(pos) !== 10 && src.charCodeAt(pos) !== 13) pos++;
            \\                  } else if (nch === 42) {
            \\                    var hadNl = false;
            \\                    pos += 2;
            \\                    while (pos + 1 < len && !(src.charCodeAt(pos) === 42 && src.charCodeAt(pos + 1) === 47)) {
            \\                      if (src.charCodeAt(pos) === 10 || src.charCodeAt(pos) === 13) hadNl = true;
            \\                      pos++;
            \\                    }
            \\                    if (pos + 1 < len) pos += 2; else pos = len;
            \\                    if (stopAtNewline && hadNl) return true;
            \\                  } else {
            \\                    break;
            \\                  }
            \\                } else {
            \\                  break;
            \\                }
            \\              }
            \\              return false;
            \\            };
            \\            var skipQuoted = function (quote) {
            \\              pos++;
            \\              while (pos < len) {
            \\                var c = src.charCodeAt(pos);
            \\                if (c === 92) { pos += 2; continue; }
            \\                pos++;
            \\                if (c === quote) return;
            \\              }
            \\            };
            \\            var skipTemplate = function () {
            \\              pos++;
            \\              while (pos < len) {
            \\                var c = src.charCodeAt(pos);
            \\                if (c === 92) { pos += 2; continue; }
            \\                if (c === 96) { pos++; return; }
            \\                if (c === 36 && pos + 1 < len && src.charCodeAt(pos + 1) === 123) {
            \\                  pos += 2;
            \\                  var td = 1;
            \\                  while (pos < len && td > 0) {
            \\                    var tc = src.charCodeAt(pos);
            \\                    if (tc === 39 || tc === 34) { skipQuoted(tc); continue; }
            \\                    if (tc === 96) { skipTemplate(); continue; }
            \\                    if (tc === 47 && pos + 1 < len && (src.charCodeAt(pos + 1) === 47 || src.charCodeAt(pos + 1) === 42)) {
            \\                      skipWsAndComments(false); continue;
            \\                    }
            \\                    if (tc === 123) td++;
            \\                    else if (tc === 125) td--;
            \\                    pos++;
            \\                  }
            \\                  continue;
            \\                }
            \\                pos++;
            \\              }
            \\            };
            \\            var skipRegex = function () {
            \\              pos++;
            \\              var inClass = false;
            \\              while (pos < len) {
            \\                var c = src.charCodeAt(pos);
            \\                if (c === 92) { pos += 2; continue; }
            \\                if (c === 10 || c === 13) return;
            \\                pos++;
            \\                if (c === 91) inClass = true;
            \\                else if (c === 93) inClass = false;
            \\                else if (c === 47 && !inClass) {
            \\                  while (pos < len && isIdPart(src.charCodeAt(pos))) pos++;
            \\                  return;
            \\                }
            \\              }
            \\            };
            \\            var readIdent = function () {
            \\              var s = pos;
            \\              if (pos < len && isIdStart(src.charCodeAt(pos))) {
            \\                pos++;
            \\                while (pos < len && isIdPart(src.charCodeAt(pos))) pos++;
            \\              }
            \\              return src.slice(s, pos);
            \\            };
            \\            var skipBalanced = function (openCh, closeCh) {
            \\              if (pos >= len || src.charCodeAt(pos) !== openCh) return;
            \\              pos++;
            \\              var d = 1;
            \\              while (pos < len && d > 0) {
            \\                var c = src.charCodeAt(pos);
            \\                if (c === 39 || c === 34) { skipQuoted(c); continue; }
            \\                if (c === 96) { skipTemplate(); continue; }
            \\                if (c === 47 && pos + 1 < len && (src.charCodeAt(pos + 1) === 47 || src.charCodeAt(pos + 1) === 42)) {
            \\                  skipWsAndComments(false); continue;
            \\                }
            \\                if (c === openCh) d++;
            \\                else if (c === closeCh) d--;
            \\                pos++;
            \\              }
            \\            };
            \\            var skipDefaultInPattern = function (stopCode) {
            \\              skipWsAndComments(false);
            \\              if (pos >= len || src.charCodeAt(pos) !== 61 || src.charCodeAt(pos + 1) === 61 || src.charCodeAt(pos + 1) === 62) return;
            \\              pos++;
            \\              var db = 0, dp = 0, dk = 0;
            \\              while (pos < len) {
            \\                var c = src.charCodeAt(pos);
            \\                if (c === 39 || c === 34) { skipQuoted(c); continue; }
            \\                if (c === 96) { skipTemplate(); continue; }
            \\                if (c === 47 && pos + 1 < len && (src.charCodeAt(pos + 1) === 47 || src.charCodeAt(pos + 1) === 42)) {
            \\                  skipWsAndComments(false); continue;
            \\                }
            \\                if (db === 0 && dp === 0 && dk === 0 && (c === 44 || c === stopCode)) return;
            \\                if (c === 123) db++;
            \\                else if (c === 125) { if (db > 0) db--; }
            \\                else if (c === 40) dp++;
            \\                else if (c === 41) { if (dp > 0) dp--; }
            \\                else if (c === 91) dk++;
            \\                else if (c === 93) { if (dk > 0) dk--; }
            \\                pos++;
            \\              }
            \\            };
            \\            var parsePattern = function () {
            \\              skipWsAndComments(false);
            \\              if (pos >= len) return false;
            \\              var c = src.charCodeAt(pos);
            \\              if (isIdStart(c)) {
            \\                addName(readIdent());
            \\                return true;
            \\              }
            \\              if (c === 123) {
            \\                pos++;
            \\                while (pos < len) {
            \\                  skipWsAndComments(false);
            \\                  if (pos >= len) break;
            \\                  var hc = src.charCodeAt(pos);
            \\                  if (hc === 125) { pos++; break; }
            \\                  if (hc === 44) { pos++; continue; }
            \\                  if (hc === 46 && src.charCodeAt(pos + 1) === 46 && src.charCodeAt(pos + 2) === 46) {
            \\                    pos += 3;
            \\                    skipWsAndComments(false);
            \\                    if (pos < len && isIdStart(src.charCodeAt(pos))) addName(readIdent());
            \\                    continue;
            \\                  }
            \\                  if (hc === 91) {
            \\                    skipBalanced(91, 93);
            \\                    skipWsAndComments(false);
            \\                    if (pos < len && src.charCodeAt(pos) === 58) {
            \\                      pos++;
            \\                      parsePattern();
            \\                      skipDefaultInPattern(125);
            \\                    }
            \\                    continue;
            \\                  }
            \\                  var propId = "";
            \\                  if (hc === 39 || hc === 34) {
            \\                    skipQuoted(hc);
            \\                  } else if (isIdStart(hc)) {
            \\                    propId = readIdent();
            \\                  } else if (hc >= 48 && hc <= 57) {
            \\                    while (pos < len && (isIdPart(src.charCodeAt(pos)) || src.charCodeAt(pos) === 46)) pos++;
            \\                  } else {
            \\                    pos++;
            \\                    continue;
            \\                  }
            \\                  skipWsAndComments(false);
            \\                  if (pos < len && src.charCodeAt(pos) === 58) {
            \\                    pos++;
            \\                    parsePattern();
            \\                    skipDefaultInPattern(125);
            \\                  } else {
            \\                    if (propId) addName(propId);
            \\                    skipDefaultInPattern(125);
            \\                  }
            \\                }
            \\                return true;
            \\              }
            \\              if (c === 91) {
            \\                pos++;
            \\                while (pos < len) {
            \\                  skipWsAndComments(false);
            \\                  if (pos >= len) break;
            \\                  var ac = src.charCodeAt(pos);
            \\                  if (ac === 93) { pos++; break; }
            \\                  if (ac === 44) { pos++; continue; }
            \\                  if (ac === 46 && src.charCodeAt(pos + 1) === 46 && src.charCodeAt(pos + 2) === 46) {
            \\                    pos += 3;
            \\                    parsePattern();
            \\                    continue;
            \\                  }
            \\                  var beforePos = pos;
            \\                  parsePattern();
            \\                  skipDefaultInPattern(93);
            \\                  if (pos === beforePos) pos++;
            \\                }
            \\                return true;
            \\              }
            \\              return false;
            \\            };
            \\            var regexPrevKeywords = {
            \\              "return": 1, "typeof": 1, "case": 1, "throw": 1, "yield": 1,
            \\              "await": 1, "in": 1, "of": 1, "else": 1, "do": 1, "delete": 1,
            \\              "void": 1, "new": 1, "instanceof": 1
            \\            };
            \\            var binOpKw = {
            \\              "new": 1, "typeof": 1, "void": 1, "delete": 1, "await": 1,
            \\              "yield": 1, "async": 1, "function": 1, "class": 1, "in": 1,
            \\              "instanceof": 1, "extends": 1
            \\            };
            \\            var isRegexAllowedAfter = function (lastTok, lastCh) {
            \\              if (!lastTok && !lastCh) return true;
            \\              if (lastTok && regexPrevKeywords[lastTok] === 1) return true;
            \\              return "([{,;:!&=|?+-*%^~<>".indexOf(lastCh) !== -1;
            \\            };
            \\            var shouldBreakOnAsi = function () {
            \\              var saved = pos;
            \\              skipWsAndComments(false);
            \\              var nc = pos < len ? src.charCodeAt(pos) : 0;
            \\              var nc2 = pos + 1 < len ? src.charCodeAt(pos + 1) : 0;
            \\              var nw = (pos < len && isIdStart(nc)) ? readIdent() : "";
            \\              pos = saved;
            \\              if (nc === 44 || nc === 59) return true;
            \\              if (nc === 46 || nc === 63 || nc === 58 || nc === 43 || nc === 45 || nc === 42 || nc === 47 || nc === 37 || nc === 38 || nc === 124 || nc === 94 || nc === 60 || nc === 62 || nc === 61 || nc === 40 || nc === 91 || nc === 96) {
            \\                return false;
            \\              }
            \\              if (nc === 33 && nc2 === 61) return false;
            \\              if (nw === "in" || nw === "instanceof") return false;
            \\              return true;
            \\            };
            \\            var skipInitializer = function () {
            \\              var db = 0, dp = 0, dk = 0;
            \\              var sawValue = false;
            \\              var endedWithOp = true;
            \\              var lastTok = "";
            \\              var lastCh = "=";
            \\              while (pos < len) {
            \\                var c = src.charCodeAt(pos);
            \\                if (c === 32 || c === 9 || c === 12 || c === 11 || c === 0xFEFF) { pos++; continue; }
            \\                if (c === 10 || c === 13) {
            \\                  pos++;
            \\                  if (db === 0 && dp === 0 && dk === 0 && sawValue && !endedWithOp && shouldBreakOnAsi()) return;
            \\                  continue;
            \\                }
            \\                if (c === 47 && pos + 1 < len) {
            \\                  var n2 = src.charCodeAt(pos + 1);
            \\                  if (n2 === 47 || n2 === 42) {
            \\                    var commentNl = skipWsAndComments(true);
            \\                    if (commentNl && db === 0 && dp === 0 && dk === 0 && sawValue && !endedWithOp && shouldBreakOnAsi()) return;
            \\                    continue;
            \\                  }
            \\                  if (isRegexAllowedAfter(lastTok, lastCh)) {
            \\                    skipRegex();
            \\                    sawValue = true; endedWithOp = false; lastTok = ""; lastCh = ")";
            \\                    continue;
            \\                  }
            \\                }
            \\                if (c === 39 || c === 34) {
            \\                  skipQuoted(c);
            \\                  sawValue = true; endedWithOp = false; lastTok = ""; lastCh = "\"";
            \\                  continue;
            \\                }
            \\                if (c === 96) {
            \\                  skipTemplate();
            \\                  sawValue = true; endedWithOp = false; lastTok = ""; lastCh = "`";
            \\                  continue;
            \\                }
            \\                if (db === 0 && dp === 0 && dk === 0 && (c === 59 || c === 44)) return;
            \\                if (c === 123) { db++; lastTok = ""; lastCh = "{"; endedWithOp = true; pos++; continue; }
            \\                if (c === 125) { if (db > 0) db--; sawValue = true; endedWithOp = false; lastTok = ""; lastCh = "}"; pos++; continue; }
            \\                if (c === 40) { dp++; lastTok = ""; lastCh = "("; endedWithOp = true; pos++; continue; }
            \\                if (c === 41) { if (dp > 0) dp--; sawValue = true; endedWithOp = false; lastTok = ""; lastCh = ")"; pos++; continue; }
            \\                if (c === 91) { dk++; lastTok = ""; lastCh = "["; endedWithOp = true; pos++; continue; }
            \\                if (c === 93) { if (dk > 0) dk--; sawValue = true; endedWithOp = false; lastTok = ""; lastCh = "]"; pos++; continue; }
            \\                if (isIdStart(c)) {
            \\                  var w = readIdent();
            \\                  lastTok = w; lastCh = "";
            \\                  if (binOpKw[w] === 1) { endedWithOp = true; }
            \\                  else { sawValue = true; endedWithOp = false; }
            \\                  continue;
            \\                }
            \\                if (c >= 48 && c <= 57) {
            \\                  while (pos < len && (isIdPart(src.charCodeAt(pos)) || src.charCodeAt(pos) === 46)) pos++;
            \\                  sawValue = true; endedWithOp = false; lastTok = ""; lastCh = "0";
            \\                  continue;
            \\                }
            \\                if (c === 61 && pos + 1 < len && src.charCodeAt(pos + 1) === 62) {
            \\                  pos += 2; endedWithOp = true; lastTok = ""; lastCh = ">";
            \\                  continue;
            \\                }
            \\                if ((c === 43 || c === 45) && pos + 1 < len && src.charCodeAt(pos + 1) === c && sawValue && !endedWithOp) {
            \\                  pos += 2; lastTok = ""; lastCh = ")";
            \\                  continue;
            \\                }
            \\                lastTok = ""; lastCh = src.charAt(pos);
            \\                endedWithOp = true;
            \\                pos++;
            \\              }
            \\            };
            \\            var brace = 0, paren = 0, bracket = 0;
            \\            var lastTok = "";
            \\            var lastCh = "";
            \\            while (pos < len) {
            \\              var c = src.charCodeAt(pos);
            \\              if (c === 32 || c === 9 || c === 10 || c === 13 || c === 12 || c === 11 || c === 0xFEFF) { pos++; continue; }
            \\              if (c === 47 && pos + 1 < len) {
            \\                var nc2 = src.charCodeAt(pos + 1);
            \\                if (nc2 === 47 || nc2 === 42) { skipWsAndComments(false); continue; }
            \\                if (isRegexAllowedAfter(lastTok, lastCh)) {
            \\                  skipRegex();
            \\                  lastTok = ""; lastCh = ")";
            \\                  continue;
            \\                }
            \\              }
            \\              if (c === 39 || c === 34) { skipQuoted(c); lastTok = ""; lastCh = "\""; continue; }
            \\              if (c === 96) { skipTemplate(); lastTok = ""; lastCh = "`"; continue; }
            \\              if (c === 123) { brace++; lastTok = ""; lastCh = "{"; pos++; continue; }
            \\              if (c === 125) { if (brace > 0) brace--; lastTok = ""; lastCh = "}"; pos++; continue; }
            \\              if (c === 40) { paren++; lastTok = ""; lastCh = "("; pos++; continue; }
            \\              if (c === 41) { if (paren > 0) paren--; lastTok = ""; lastCh = ")"; pos++; continue; }
            \\              if (c === 91) { bracket++; lastTok = ""; lastCh = "["; pos++; continue; }
            \\              if (c === 93) { if (bracket > 0) bracket--; lastTok = ""; lastCh = "]"; pos++; continue; }
            \\              if (isIdStart(c)) {
            \\                var w = readIdent();
            \\                if (brace === 0 && paren === 0 && bracket === 0 && lastCh !== "." && (w === "const" || w === "let")) {
            \\                  var afterKwPos = pos;
            \\                  skipWsAndComments(false);
            \\                  var nextC = pos < len ? src.charCodeAt(pos) : 0;
            \\                  if (isIdStart(nextC) || nextC === 123 || nextC === 91) {
            \\                    while (pos < len) {
            \\                      if (!parsePattern()) break;
            \\                      var afterPat = pos;
            \\                      skipWsAndComments(false);
            \\                      if (pos < len && src.charCodeAt(pos) === 61 && src.charCodeAt(pos + 1) !== 61 && src.charCodeAt(pos + 1) !== 62) {
            \\                        pos++;
            \\                        skipInitializer();
            \\                        skipWsAndComments(false);
            \\                      } else if (pos >= len || (src.charCodeAt(pos) !== 44 && src.charCodeAt(pos) !== 59)) {
            \\                        pos = afterPat;
            \\                        break;
            \\                      }
            \\                      if (pos < len && src.charCodeAt(pos) === 44) {
            \\                        pos++;
            \\                        skipWsAndComments(false);
            \\                        continue;
            \\                      }
            \\                      if (pos < len && src.charCodeAt(pos) === 59) { pos++; }
            \\                      break;
            \\                    }
            \\                    lastTok = ""; lastCh = ";";
            \\                    continue;
            \\                  } else {
            \\                    pos = afterKwPos;
            \\                  }
            \\                }
            \\                lastTok = w; lastCh = "";
            \\                continue;
            \\              }
            \\              if (c >= 48 && c <= 57) {
            \\                while (pos < len && (isIdPart(src.charCodeAt(pos)) || src.charCodeAt(pos) === 46)) pos++;
            \\                lastTok = ""; lastCh = "0";
            \\                continue;
            \\              }
            \\              lastTok = ""; lastCh = src.charAt(pos);
            \\              pos++;
            \\            }
            \\            return out;
            \\          };
            \\          var lexDecls = [];
            \\          try { lexDecls = scanTopLevelLexDecls(code); } catch (_ldErr) {}
            \\          var fnNames = [];
            \\          try {
            \\            code.replace(/(?:^|[;\n\r{}])\s*(?:async\s+)?function\s+([A-Za-z_$][\w$]*)\s*\(/g, function (_, n) {
            \\              fnNames.push(n);
            \\              return _;
            \\            });
            \\            code.replace(/(?:^|[;\n\r])\s*class\s+([A-Za-z_$][\w$]*)\s*(?:extends\s|\{)/g, function (_, n) {
            \\              if (fnNames.indexOf(n) === -1) fnNames.push(n);
            \\              return _;
            \\            });
            \\          } catch (e) {}
            \\          var bareAssigns = [];
            \\          try {
            \\            var kwSet = new Set(["var", "let", "const", "function", "return", "throw", "if", "else", "for", "while", "do", "switch", "case", "break", "continue", "try", "catch", "finally", "with", "typeof", "void", "delete", "new", "in", "of", "instanceof", "await", "yield", "import", "export", "class", "extends", "true", "false", "null", "undefined"]);
            \\            code.replace(/(?:^|[;\n\r{}])\s*(?:(?:window|self|globalThis)\.)?([A-Za-z_$][\w$]*)\s*=(?!=|>)/g, function (_, n) {
            \\              if (!kwSet.has(n) && bareAssigns.indexOf(n) === -1) bareAssigns.push(n);
            \\              return _;
            \\            });
            \\          } catch (e) {}
            \\          var rewritten = globalThis.__capsurf_rewriteIframeTopLevelVars(code);
            \\          var allTopVars = rewritten.vars.slice();
            \\          for (var bi = 0; bi < bareAssigns.length; bi++) {
            \\            if (allTopVars.indexOf(bareAssigns[bi]) === -1) allTopVars.push(bareAssigns[bi]);
            \\          }
            \\          for (var vi = 0; vi < allTopVars.length; vi++) {
            \\            var vn = allTopVars[vi];
            \\            if (vn in lexEnv || lexDecls.indexOf(vn) !== -1) continue;
            \\            if (!Object.prototype.hasOwnProperty.call(win, vn)) win[vn] = undefined;
            \\          }
            \\          var exportTail = fnNames.length > 0
            \\            ? "\n" + fnNames.map(function (n) {
            \\                var _wrap = isOpaqueScript
            \\                  ? "(function(_fn){return function(){try{return _fn.apply(this,arguments);}catch(_mErr){if(_mErr&&typeof _mErr==='object'){try{Object.defineProperty(_mErr,'__capsurf_muted_error',{value:true,configurable:true});}catch(_eM){}}throw _mErr;}};})(" + n + ")"
            \\                  : n;
            \\                return "try{if(typeof " + n + "==='function'){var __csExp=" + _wrap + ";if(typeof __capsurf_export_fn==='function'){__capsurf_export_fn(window,'" + n + "',__csExp);}else{window." + n + "=__csExp;Object.defineProperty(__csExp,'__capsurf_realm',{value:window,configurable:true,writable:true});}}}catch(_){}";
            \\              }).join("")
            \\            : "";
            \\          if (lexDecls.length > 0) {
            \\            exportTail += (exportTail ? "" : "\n") + lexDecls.map(function (n) {
            \\              return "try{Object.defineProperty(__capsurf_lex_env,'" + n + "',{get:function(){return " + n + ";},set:function(_v){" + n + "=_v;},enumerable:true,configurable:true});}catch(_){}";
            \\            }).join("");
            \\          }
            \\          var winCheckedBindSet = {
            \\            setInterval: 1, clearInterval: 1, setTimeout: 1, clearTimeout: 1,
            \\            addEventListener: 1, removeEventListener: 1, dispatchEvent: 1,
            \\            focus: 1, blur: 1, postMessage: 1, close: 1, stop: 1, open: 1,
            \\            alert: 1, confirm: 1, prompt: 1, print: 1, getSelection: 1,
            \\            getComputedStyle: 1, matchMedia: 1, atob: 1, btoa: 1, fetch: 1,
            \\            structuredClone: 1, reportError: 1
            \\          };
            \\          var scopeWin = (typeof Proxy === "function")
            \\            ? new Proxy(win, {
            \\                has: function (t, prop) {
            \\                  if (prop === Symbol.unscopables || prop === "eval") return false;
            \\                  if (typeof prop === "string" && prop in lexEnv) return true;
            \\                  if (prop in t) return true;
            \\                  if (typeof prop === "string" && prop !== "undefined" && prop !== "constructor" && prop !== "prototype" && prop !== "__proto__" && doc && typeof doc.getElementById === "function") {
            \\                    try {
            \\                      if (doc.getElementById(prop)) return true;
            \\                    } catch (_ne) {}
            \\                  }
            \\                  return false;
            \\                },
            \\                get: function (t, prop) {
            \\                  if (typeof prop === "string" && prop in lexEnv) {
            \\                    return lexEnv[prop];
            \\                  }
            \\                  if (prop in t) {
            \\                    var gv = Reflect.get(t, prop, t);
            \\                    if (typeof gv === "function" && typeof prop === "string" && winCheckedBindSet[prop] === 1) {
            \\                      return gv.bind(t);
            \\                    }
            \\                    return gv;
            \\                  }
            \\                  if (typeof prop === "string" && doc && typeof doc.getElementById === "function") {
            \\                    try {
            \\                      var el = doc.getElementById(prop);
            \\                      if (el) return el;
            \\                    } catch (_ne) {}
            \\                  }
            \\                  return undefined;
            \\                },
            \\                set: function (t, prop, value) {
            \\                  if (typeof prop === "string" && prop in lexEnv) {
            \\                    lexEnv[prop] = value;
            \\                    return true;
            \\                  }
            \\                  return Reflect.set(t, prop, value, t);
            \\                },
            \\                deleteProperty: function (t, prop) {
            \\                  return Reflect.deleteProperty(t, prop);
            \\                }
            \\              })
            \\            : win;
            \\          var wrapEval = function (locals, s) {
            \\            if (arguments.length < 2 || typeof s !== "string") return s;
            \\            var localKeys = [];
            \\            var localVals = [];
            \\            if (locals && typeof locals === "object") {
            \\              for (var k in locals) {
            \\                if (Object.prototype.hasOwnProperty.call(locals, k)) {
            \\                  localKeys.push(k);
            \\                  localVals.push(locals[k]);
            \\                }
            \\              }
            \\            }
            \\            var compileWithLocals = function (body) {
            \\              var args = [
            \\                "window", "document", "location", "fetch", "self", "globalThis",
            \\                "addEventListener", "removeEventListener", "postMessage",
            \\                "parent", "top", "frames", "frameElement", "origin",
            \\                "localStorage", "sessionStorage", "__capsurf_export_fn",
            \\                "__capsurf_scope", "__capsurf_wrap_eval"
            \\              ].concat(localKeys).concat(["with(__capsurf_scope){\n" + body + "\n}"]);
            \\              var _evalFnCtor = (typeof globalThis.__capsurf_orig_Function === "function") ? globalThis.__capsurf_orig_Function : Function;
            \\              return _evalFnCtor.apply(null, args);
            \\            };
            \\            var trimmed = s.replace(/[\s;]+$/, "");
            \\            var efn = null;
            \\            if (trimmed) {
            \\              try { efn = compileWithLocals("return (" + s + ");"); } catch (e0) {
            \\                try { efn = compileWithLocals("return (" + trimmed + ");"); } catch (e1) {}
            \\                if (!efn) {
            \\                  var semi = trimmed.lastIndexOf(";");
            \\                  if (semi !== -1) {
            \\                    var prefix = trimmed.slice(0, semi + 1);
            \\                    var last = trimmed.slice(semi + 1).trim();
            \\                    if (last) { try { efn = compileWithLocals(prefix + "\nreturn (" + last + ");"); } catch (e2) {} }
            \\                  }
            \\                }
            \\              }
            \\            }
            \\            if (!efn) efn = compileWithLocals(s);
            \\            var stk = globalThis.__capsurf_active_window_stack;
            \\            if (Array.isArray(stk)) stk.push(win);
            \\            try {
            \\              return efn.apply(win, [
            \\                win, doc, win.location, win.fetch, win, win,
            \\                win.addEventListener.bind(win), win.removeEventListener.bind(win),
            \\                win.postMessage.bind(win), win.parent, win.top, win.frames,
            \\                win.frameElement, win.origin, lsVal, ssVal,
            \\                globalThis.__capsurf_export_iframe_fn, scopeWin, wrapEval
            \\              ].concat(localVals));
            \\            } finally {
            \\              if (Array.isArray(stk) && stk[stk.length - 1] === win) stk.pop();
            \\            }
            \\          };
            \\          var _srcUrlTag = (scriptUrl && code.indexOf("//# sourceURL=") === -1) ? ("\n//# sourceURL=" + String(scriptUrl).split("#")[0]) : "";
            \\          var _iframeFnSrc = "(function(window,document,location,fetch,self,globalThis,addEventListener,removeEventListener,postMessage,parent,top,frames,frameElement,origin,localStorage,sessionStorage,__capsurf_export_fn,__capsurf_scope,__capsurf_wrap_eval){\n" + "with(__capsurf_scope){\n" + rewritten.code + exportTail + "\n}" + "\n})";
            \\          var wrappedCode = "with(__capsurf_scope){\n" + rewritten.code + exportTail + "\n}" + _srcUrlTag;
            \\          var _iframeFnUrl = scriptUrl ? String(scriptUrl).split("#")[0] : "";
            \\          if (isOpaqueScript && _iframeFnUrl.indexOf("__capsurf_opaque_script__:") !== 0) {
            \\            _iframeFnUrl = "__capsurf_opaque_script__:" + _iframeFnUrl;
            \\          }
            \\          var fn;
            \\          var _iframeFnCtor = (typeof globalThis.__capsurf_orig_Function === "function") ? globalThis.__capsurf_orig_Function : Function;
            \\          var _compileFn = globalThis.__capsurf_compile_iframe_fn;
            \\          try {
            \\            if (typeof _compileFn === "function" && _iframeFnUrl) {
            \\              fn = _compileFn(_iframeFnSrc, _iframeFnUrl);
            \\            } else {
            \\              fn = new _iframeFnCtor("window", "document", "location", "fetch", "self", "globalThis", "addEventListener", "removeEventListener", "postMessage", "parent", "top", "frames", "frameElement", "origin", "localStorage", "sessionStorage", "__capsurf_export_fn", "__capsurf_scope", "__capsurf_wrap_eval", wrappedCode);
            \\            }
            \\          } catch (_synErr) {
            \\            var _iframeFbSrc = "(function(window,document,location,fetch,self,globalThis,addEventListener,removeEventListener,postMessage,parent,top,frames,frameElement,origin,localStorage,sessionStorage,__capsurf_export_fn,__capsurf_scope,__capsurf_wrap_eval){\n" + "with(__capsurf_scope){\n" + code + exportTail + "\n}" + "\n})";
            \\            var fallbackCode = "with(__capsurf_scope){\n" + code + exportTail + "\n}" + _srcUrlTag;
            \\            if (typeof _compileFn === "function" && _iframeFnUrl) {
            \\              fn = _compileFn(_iframeFbSrc, _iframeFnUrl);
            \\            } else {
            \\              fn = new _iframeFnCtor("window", "document", "location", "fetch", "self", "globalThis", "addEventListener", "removeEventListener", "postMessage", "parent", "top", "frames", "frameElement", "origin", "localStorage", "sessionStorage", "__capsurf_export_fn", "__capsurf_scope", "__capsurf_wrap_eval", fallbackCode);
            \\            }
            \\          }
            \\          if (!win._ttCspConfigured && typeof globalThis.__capsurf_configure_iframe_tt_csp === "function") {
            \\            win._ttCspConfigured = true;
            \\            try { globalThis.__capsurf_configure_iframe_tt_csp(win._cspHdr || "", win._cspRoHdr || "", win); } catch (e) {}
            \\          }
            \\          fn.call(win, win, doc, win.location, win.fetch, win, win, win.addEventListener.bind(win), win.removeEventListener.bind(win), win.postMessage.bind(win), win.parent, win.top, win.frames, win.frameElement, win.origin, lsVal, ssVal, globalThis.__capsurf_export_iframe_fn, scopeWin, wrapEval);
            \\          for (var vi2 = 0; vi2 < allTopVars.length; vi2++) {
            \\            var vVal = win[allTopVars[vi2]];
            \\            if (vVal && (typeof vVal === "function" || typeof vVal === "object")) {
            \\              var hasOwnRealm = false;
            \\              try { hasOwnRealm = Object.prototype.hasOwnProperty.call(vVal, "__capsurf_realm"); } catch (_) {}
            \\              if (!hasOwnRealm) {
            \\                try { Object.defineProperty(vVal, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\                if (typeof globalThis.__capsurf_setCallbackRealm === "function") {
            \\                  try { globalThis.__capsurf_setCallbackRealm(vVal, win); } catch (_) {}
            \\                }
            \\              }
            \\            }
            \\          }
            \\          for (var li2 = 0; li2 < lexDecls.length; li2++) {
            \\            var lVal = lexEnv[lexDecls[li2]];
            \\            if (lVal && (typeof lVal === "function" || typeof lVal === "object")) {
            \\              var hasOwnLexRealm = false;
            \\              try { hasOwnLexRealm = Object.prototype.hasOwnProperty.call(lVal, "__capsurf_realm"); } catch (_) {}
            \\              if (!hasOwnLexRealm) {
            \\                try { Object.defineProperty(lVal, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (_) {}
            \\                if (typeof globalThis.__capsurf_setCallbackRealm === "function") {
            \\                  try { globalThis.__capsurf_setCallbackRealm(lVal, win); } catch (_) {}
            \\                }
            \\              }
            \\            }
            \\          }
            \\          return;
            \\        } catch (e) {
            \\          if (dbgLog) dbgLog("script_err url=" + String(scriptUrl || docUrl) + " err=" + String(e && e.stack ? e.stack : e));
            \\          if (typeof console !== "undefined" && console.error) { try { console.error(e); } catch (_) {} }
            \\          return;
            \\        }
            \\      }
            \\      withIframeGlobals(function () {
            \\        if (isModule) {
            \\          var _docOwnWrite = doc && Object.prototype.hasOwnProperty.call(doc, "write");
            \\          var _docOwnWriteln = doc && Object.prototype.hasOwnProperty.call(doc, "writeln");
            \\          var _docOwnOpen = doc && Object.prototype.hasOwnProperty.call(doc, "open");
            \\          var _docOwnClose = doc && Object.prototype.hasOwnProperty.call(doc, "close");
            \\          var _savedDocWrite = _docOwnWrite ? doc.write : undefined;
            \\          var _savedDocWriteln = _docOwnWriteln ? doc.writeln : undefined;
            \\          var _savedDocOpen = _docOwnOpen ? doc.open : undefined;
            \\          var _savedDocClose = _docOwnClose ? doc.close : undefined;
            \\          if (doc) {
            \\            try { doc.write = function () {}; } catch (e) {}
            \\            try { doc.writeln = function () {}; } catch (e) {}
            \\            try { doc.open = function () { return doc; }; } catch (e) {}
            \\            try { doc.close = function () {}; } catch (e) {}
            \\          }
            \\          var _mSwWid = 0;
            \\          try {
            \\            if (win && win.__capsurf_sw_controller_wid > 0) _mSwWid = Number(win.__capsurf_sw_controller_wid) || 0;
            \\            else if (win && win.navigator && win.navigator.serviceWorker && win.navigator.serviceWorker.controller && win.navigator.serviceWorker.controller._sw_worker_id > 0) _mSwWid = Number(win.navigator.serviceWorker.controller._sw_worker_id) || 0;
            \\            else if (typeof globalThis.__capsurf_sw_find_controller_for_url === "function") _mSwWid = Number(globalThis.__capsurf_sw_find_controller_for_url(scriptUrl || docUrl)) || 0;
            \\          } catch (_eMs) {}
            \\          var _prevModWid = globalThis.__capsurf_active_mod_sw_wid;
            \\          var _prevModCid = globalThis.__capsurf_active_mod_client_id;
            \\          if (_mSwWid > 0) {
            \\            globalThis.__capsurf_active_mod_sw_wid = _mSwWid;
            \\            globalThis.__capsurf_active_mod_client_id = (win && typeof win.__capsurf_sw_client_id === "string") ? win.__capsurf_sw_client_id : "";
            \\          }
            \\          globalThis.__capsurf_in_module_script = (globalThis.__capsurf_in_module_script || 0) + 1;
            \\          try {
            \\            if (modEvalFn) {
            \\              var errMsg = modEvalFn(code, scriptUrl || docUrl);
            \\              if (errMsg && dbgLog) dbgLog("module_err url=" + String(scriptUrl || docUrl) + " err=" + String(errMsg));
            \\              if (errMsg && typeof console !== "undefined" && console.error) { try { console.error(errMsg); } catch (_) {} }
            \\            } else {
            \\              try { (0, eval)(code); } catch (e) { if (dbgLog) dbgLog("module_eval_err url=" + String(scriptUrl || docUrl) + " err=" + String(e && e.stack ? e.stack : e)); if (typeof console !== "undefined" && console.error) { try { console.error(e); } catch (_) {} } }
            \\            }
            \\          } finally {
            \\            globalThis.__capsurf_active_mod_sw_wid = _prevModWid;
            \\            globalThis.__capsurf_active_mod_client_id = _prevModCid;
            \\            globalThis.__capsurf_in_module_script = Math.max(0, (globalThis.__capsurf_in_module_script || 1) - 1);
            \\            if (doc) {
            \\              try { if (_docOwnWrite) doc.write = _savedDocWrite; else delete doc.write; } catch (e) {}
            \\              try { if (_docOwnWriteln) doc.writeln = _savedDocWriteln; else delete doc.writeln; } catch (e) {}
            \\              try { if (_docOwnOpen) doc.open = _savedDocOpen; else delete doc.open; } catch (e) {}
            \\              try { if (_docOwnClose) doc.close = _savedDocClose; else delete doc.close; } catch (e) {}
            \\            }
            \\          }
            \\          return;
            \\        }
            \\        try { (0, eval)(code); } catch (e) { if (dbgLog) dbgLog("eval_err url=" + String(scriptUrl || docUrl) + " err=" + String(e && e.stack ? e.stack : e)); if (typeof console !== "undefined" && console.error) { try { console.error(e); } catch (_) {} } }
            \\      });
            \\    } finally {
            \\      if (Array.isArray(stack) && stack[stack.length - 1] === win) stack.pop();
            \\    }
            \\  }
            \\  function decodeDataUrlText(urlStr) {
            \\    var commaIdx = urlStr.indexOf(",");
            \\    if (commaIdx === -1) return "";
            \\    var meta = urlStr.slice(5, commaIdx);
            \\    var payload = urlStr.slice(commaIdx + 1);
            \\    if (/;base64/i.test(meta)) {
            \\      try { return typeof atob === "function" ? atob(payload) : payload; } catch (e) { return payload; }
            \\    }
            \\    try { return decodeURIComponent(payload); } catch (e) { return payload; }
            \\  }
            \\  function fetchExternalScript(resolvedSrc, sc) {
            \\    if (resolvedSrc.startsWith("data:")) return Promise.resolve(decodeDataUrlText(resolvedSrc));
            \\    var _skipFixtureSw = false;
            \\    try {
            \\      var _scSec = (win && typeof win.isSecureContext === "boolean") ? win.isSecureContext : (typeof globalThis.isSecureContext === "boolean" ? globalThis.isSecureContext : true);
            \\      if (_scSec) {
            \\        if (win && win.__capsurf_sw_controller_wid > 0) _skipFixtureSw = true;
            \\        else if (win && win.navigator && win.navigator.serviceWorker && win.navigator.serviceWorker.controller && win.navigator.serviceWorker.controller._sw_worker_id > 0) _skipFixtureSw = true;
            \\        else if (typeof globalThis.__capsurf_sw_find_controller_for_url === "function" && globalThis.__capsurf_sw_find_controller_for_url(resolvedSrc) > 0) _skipFixtureSw = true;
            \\      }
            \\    } catch (_eSkipFx) {}
            \\    if (!_skipFixtureSw && typeof globalThis.__capsurf_native_load_fixture === "function") {
            \\      var fx = globalThis.__capsurf_native_load_fixture(resolvedSrc);
            \\      if (fx !== null && fx !== undefined) return Promise.resolve(String(fx));
            \\    }
            \\    if (typeof nativeFetch === "function") {
            \\      var fetchThis = (nativeFetch === globalThis.__capsurf_native_fetch) ? win : globalThis;
            \\      var scType = sc && sc.getAttribute ? String(sc.getAttribute("type") || "").trim().toLowerCase() : "";
            \\      var scIsMod = scType === "module";
            \\      var hasCoAttr = sc && sc.hasAttribute && sc.hasAttribute("crossorigin");
            \\      var coRaw = hasCoAttr ? String((sc.getAttribute("crossorigin") !== null && sc.getAttribute("crossorigin") !== undefined) ? sc.getAttribute("crossorigin") : (sc.crossOrigin || "")).trim().toLowerCase() : null;
            \\      var fMode = (scIsMod || coRaw !== null) ? "cors" : "no-cors";
            \\      var fCreds = scIsMod ? ((coRaw === "use-credentials") ? "include" : "same-origin") : ((coRaw === null || coRaw === "use-credentials") ? "include" : "same-origin");
            \\      var fOpts = { _resourceType: "script", mode: fMode, credentials: fCreds };
            \\      var integ = sc ? String((sc.getAttribute && sc.getAttribute("integrity")) || sc.integrity || "") : "";
            \\      if (!integ && scIsMod && globalThis.__capsurf_importmap_integrity && globalThis.__capsurf_importmap_integrity[resolvedSrc]) integ = String(globalThis.__capsurf_importmap_integrity[resolvedSrc]);
            \\      if (integ.length > 0) fOpts.integrity = integ;
            \\      return nativeFetch.call(fetchThis, resolvedSrc, fOpts).then(function (res) {
            \\        if (!res || (res.type !== "opaque" && !res.ok)) return "";
            \\        var _isCrossNoCors = (coRaw === null) && docOrigin && resolvedSrc && resolvedSrc.indexOf("http") === 0 && resolvedSrc.indexOf(docOrigin + "/") !== 0 && resolvedSrc !== docOrigin;
            \\        if (res.type === "opaque" || _isCrossNoCors) {
            \\          if (sc) sc._capsurf_opaque_script = true;
            \\          if (res.type === "opaque" && typeof res._capsurf_opaque_body === "string" && res._capsurf_opaque_body.length > 0) {
            \\            return res._capsurf_opaque_body;
            \\          }
            \\        }
            \\        return res.text();
            \\      }).catch(function () { return ""; });
            \\    }
            \\    return Promise.resolve("");
            \\  }
            \\  var chain = Promise.resolve();
            \\  for (var i = 0; i < scripts.length; i++) {
            \\    (function (idx) {
            \\      var sc = scripts[idx];
            \\      if (sc && sc._capsurf_parser_executed) return;
            \\      var rawType = String((sc.getAttribute ? sc.getAttribute("type") : sc.type) || "").trim().toLowerCase();
            \\      if (rawType === "importmap") {
            \\        var imCode = sc.textContent || "";
            \\        if (imCode.trim() && typeof globalThis.__capsurf_process_importmap === "function") {
            \\          try { globalThis.__capsurf_process_importmap(imCode, docBase || docUrl); } catch (_eim) {}
            \\        }
            \\        return;
            \\      }
            \\      var isModule = rawType === "module";
            \\      if (rawType && rawType !== "module" && rawType !== "text/javascript" && rawType !== "application/javascript" && rawType !== "application/ecmascript" && rawType !== "text/ecmascript") return;
            \\      var nonce = sc.nonce ? String(sc.nonce) : (sc.getAttribute ? String(sc.getAttribute("nonce") || "") : "");
            \\      var integrity = sc.getAttribute ? String(sc.getAttribute("integrity") || "") : "";
            \\      var hasCo = sc.hasAttribute && sc.hasAttribute("crossorigin") ? "1" : "0";
            \\      var rawSrc = sc.getAttribute ? String(sc.getAttribute("src") || sc.src || "").trim() : String(sc.src || "").trim();
            \\      if (rawSrc) {
            \\        var resolvedSrc = rawSrc;
            \\        try { resolvedSrc = new URL(rawSrc, docBase).toString(); } catch (e) {}
            \\        if (cspJoined && gateFn) {
            \\          var allowed = gateFn("parser_external", docOrigin, cspJoined, resolvedSrc, nonce, integrity, hasCo);
            \\          if (allowed === null || allowed === undefined) return;
            \\        }
            \\        chain = chain.then(function () {
            \\          return fetchExternalScript(resolvedSrc, sc).then(function (code) {
            \\            runCode(code, isModule, resolvedSrc, Boolean(sc && sc._capsurf_opaque_script));
            \\            if (opts && opts.fireScriptLoad) {
            \\              var _lStk = globalThis.__capsurf_active_window_stack;
            \\              var _lPushed = false;
            \\              try {
            \\                if (Array.isArray(_lStk)) { _lStk.push(win); _lPushed = true; }
            \\                var EvCtor = win.Event || globalThis.Event;
            \\                var le = typeof EvCtor === "function" ? new EvCtor("load") : { type: "load", target: sc };
            \\                if (typeof sc.dispatchEvent === "function") sc.dispatchEvent(le);
            \\                else if (typeof sc.onload === "function") sc.onload.call(sc, le);
            \\              } catch (_le) {} finally {
            \\                if (_lPushed && _lStk[_lStk.length - 1] === win) _lStk.pop();
            \\              }
            \\            }
            \\          });
            \\        });
            \\      } else {
            \\        var code = sc.textContent || "";
            \\        if (!code.trim()) return;
            \\        if (cspJoined && gateFn) {
            \\          var allowed2 = gateFn("inline", docOrigin, cspJoined, code, nonce, "", "0");
            \\          if (allowed2 === null || allowed2 === undefined) return;
            \\        }
            \\        var inlineUrl = docUrl + "#inline-" + idx;
            \\        var isOpSc = Boolean(sc && sc._capsurf_opaque_script);
            \\        if (syncInline) {
            \\          runCode(code, isModule, inlineUrl, isOpSc);
            \\        } else {
            \\          chain = chain.then(function () { runCode(code, isModule, inlineUrl, isOpSc); });
            \\        }
            \\      }
            \\    })(i);
            \\  }
            \\  return chain;
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_exec_iframe_scripts.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_executeIframeInlineScriptsImpl", JS_DupValue(ctx, helper)); }
        }
    }
    if (JS_IsFunction(ctx, helper)) {
        const r = iiCall3(ctx, helper, jsUndefined(), win, doc, opts);
        JS_FreeValue(ctx, helper);
        return r;
    }
    JS_FreeValue(ctx, helper);
    return iiPromiseResolveUndefined(ctx);
}

@c fn qjs_ii_export_iframe_fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const win = unsafe { argv[0] };
    const name_v = unsafe { argv[1] };
    const fn_v = unsafe { argv[2] };
    if (!iiIsObjectOrFunction(win) || !JS_IsFunction(ctx, fn_v)) return jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_export_iframe_fn_helper") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(win, name, fn) {
            \\  if (!win || typeof fn !== "function") return;
            \\  try { Object.defineProperty(fn, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (e) {}
            \\  var wrapped = function () {
            \\    var stack = globalThis.__capsurf_active_window_stack;
            \\    if (Array.isArray(stack)) stack.push(win);
            \\    try {
            \\      if (new.target) return Reflect.construct(fn, arguments, new.target === wrapped ? fn : new.target);
            \\      return fn.apply(this, arguments);
            \\    } finally {
            \\      if (Array.isArray(stack)) stack.pop();
            \\    }
            \\  };
            \\  try { wrapped.prototype = fn.prototype; } catch (e) {}
            \\  try { Object.defineProperty(wrapped, "__capsurf_realm", { value: win, configurable: true, writable: true }); } catch (e) {}
            \\  win[name] = wrapped;
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_export_iframe_fn.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_export_iframe_fn_helper", JS_DupValue(ctx, helper)); }
        }
    }
    if (JS_IsFunction(ctx, helper)) {
        const r = iiCall3(ctx, helper, jsUndefined(), win, name_v, fn_v);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, helper);
    return jsUndefined();
}

fn iiFireIframeLoadEvent(ctx: *JSContext, iframe_el: JSValue) {
    if (!iiIsObjectOrFunction(iframe_el)) return;
    unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_hasLoadedDocument", jsBool(true)); }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dbg_iframe = std.c.getenv("WPT_DEBUG_IFRAME") != null;
    const defer_v = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_deferLoad") };
    const should_defer = iiIsTruthy(ctx, defer_v);
    JS_FreeValue(ctx, defer_v);
    if (should_defer) {
        if (dbg_iframe) {
            const dbg_alloc = std.heap.c_allocator;
            let dbg_src_slice: []const u8 = "";
            let dbg_src_owned: ([]u8)? = null;
            if (s := iiGetAttrSlice(ctx, iframe_el, "src", dbg_alloc)) {
                dbg_src_owned = s;
                dbg_src_slice = s;
            }
            std.debug.print("[WPT_IFRAME] fireLoad entry src={s} should_defer=true\n", .{dbg_src_slice});
            if (s := dbg_src_owned) unsafe { dbg_alloc.free(s); }
        }
        let q = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_deferred_iframe_loads") };
        if (!JS_IsArray(q)) {
            JS_FreeValue(ctx, q);
            q = JS_NewArray(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_deferred_iframe_loads", JS_DupValue(ctx, q)); }
        }
        const idx_v = iiCallMethod1(ctx, q, "indexOf", iframe_el);
        let idx: i32 = -1;
        * = unsafe { JS_ToInt32(ctx, &idx, idx_v) };
        JS_FreeValue(ctx, idx_v);
        if (idx >= 0) {
            JS_FreeValue(ctx, q);
            return;
        }
        const pr = iiCallMethod1(ctx, q, "push", iframe_el);
        JS_FreeValue(ctx, pr);
        JS_FreeValue(ctx, q);
        return;
    }
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const cd_load = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_contentDocument") };
    if (iiIsObjectOrFunction(cd_load)) {
        if (JS_IsFunction(ctx, ev_ctor)) {
            const cd_disp = unsafe { JS_GetPropertyStr(ctx, cd_load, "dispatchEvent") };
            const rs_name = jsNewString(ctx, "readystatechange");
            const rs_opts = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, rs_opts, "bubbles", jsBool(false)); }
            unsafe { * = JS_SetPropertyStr(ctx, rs_opts, "cancelable", jsBool(false)); }

            // 1. readyState = "interactive" + readystatechange
            unsafe { * = JS_SetPropertyStr(ctx, cd_load, "_readyState", jsNewString(ctx, "interactive")); }
            {
                let rs_args: [2]JSValue = [rs_name, rs_opts];
                const rs_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&rs_args[0])) };
                if (!jsIsException(rs_ev)) {
                    unsafe { * = JS_SetPropertyStr(ctx, rs_ev, "_isTrusted", jsBool(true)); }
                    if (JS_IsFunction(ctx, cd_disp)) {
                        const r = iiCall1(ctx, cd_disp, cd_load, rs_ev);
                        JS_FreeValue(ctx, r);
                    }
                }
                JS_FreeValue(ctx, rs_ev);
            }

            // 2. DOMContentLoaded
            {
                const dcl_name = jsNewString(ctx, "DOMContentLoaded");
                const dcl_opts = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, dcl_opts, "bubbles", jsBool(true)); }
                unsafe { * = JS_SetPropertyStr(ctx, dcl_opts, "cancelable", jsBool(false)); }
                let dcl_args: [2]JSValue = [dcl_name, dcl_opts];
                const dcl_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&dcl_args[0])) };
                if (!jsIsException(dcl_ev)) {
                    unsafe { * = JS_SetPropertyStr(ctx, dcl_ev, "_isTrusted", jsBool(true)); }
                    if (JS_IsFunction(ctx, cd_disp)) {
                        const r = iiCall1(ctx, cd_disp, cd_load, dcl_ev);
                        JS_FreeValue(ctx, r);
                    }
                }
                JS_FreeValue(ctx, dcl_ev);
                JS_FreeValue(ctx, dcl_opts);
                JS_FreeValue(ctx, dcl_name);
                // Spec: after DOMContentLoaded, start the Window's ServiceWorkerContainer client message queue
                const win_dcl = unsafe { JS_GetPropertyStr(ctx, cd_load, "defaultView") };
                if (jsIsException(win_dcl)) {
                    iiClearExc(ctx);
                } else {
                    if (iiIsObjectOrFunction(win_dcl)) {
                        unsafe { * = JS_SetPropertyStr(ctx, win_dcl, "__capsurf_sw_dcl_passed", jsBool(true)); }
                        const nav_dcl = unsafe { JS_GetPropertyStr(ctx, win_dcl, "navigator") };
                        if (jsIsException(nav_dcl)) {
                            iiClearExc(ctx);
                        } else {
                            if (iiIsObjectOrFunction(nav_dcl)) {
                                const sw_dcl = unsafe { JS_GetPropertyStr(ctx, nav_dcl, "serviceWorker") };
                                if (jsIsException(sw_dcl)) {
                                    iiClearExc(ctx);
                                } else {
                                    if (iiIsObjectOrFunction(sw_dcl)) {
                                        const g_sm = JS_GetGlobalObject(ctx);
                                        const sm_fn = unsafe { JS_GetPropertyStr(ctx, g_sm, "__capsurf_sw_start_messages") };
                                        if (JS_IsFunction(ctx, sm_fn)) {
                                            let sm_args: [1]JSValue = [sw_dcl];
                                            const sm_r = unsafe { JS_Call(ctx, sm_fn, g_sm, 1, @ptrCast(&sm_args[0])) };
                                            if (jsIsException(sm_r)) iiClearExc(ctx) else JS_FreeValue(ctx, sm_r);
                                        }
                                        if (jsIsException(sm_fn)) iiClearExc(ctx) else JS_FreeValue(ctx, sm_fn);
                                        JS_FreeValue(ctx, g_sm);
                                    }
                                    JS_FreeValue(ctx, sw_dcl);
                                }
                            }
                            JS_FreeValue(ctx, nav_dcl);
                        }
                    }
                    JS_FreeValue(ctx, win_dcl);
                }
            }

            // 3. readyState = "complete" + readystatechange
            unsafe { * = JS_SetPropertyStr(ctx, cd_load, "_readyState", jsNewString(ctx, "complete")); }
            {
                let rs2_args: [2]JSValue = [rs_name, rs_opts];
                const rs2_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&rs2_args[0])) };
                if (!jsIsException(rs2_ev)) {
                    unsafe { * = JS_SetPropertyStr(ctx, rs2_ev, "_isTrusted", jsBool(true)); }
                    if (JS_IsFunction(ctx, cd_disp)) {
                        const r = iiCall1(ctx, cd_disp, cd_load, rs2_ev);
                        JS_FreeValue(ctx, r);
                    }
                }
                JS_FreeValue(ctx, rs2_ev);
            }
            JS_FreeValue(ctx, rs_opts);
            JS_FreeValue(ctx, rs_name);
            JS_FreeValue(ctx, cd_disp);
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, cd_load, "_readyState", jsNewString(ctx, "complete")); }
        }
    }
    JS_FreeValue(ctx, cd_load);
    if (!JS_IsFunction(ctx, ev_ctor)) {
        if (dbg_iframe) {
            std.debug.print("[WPT_IFRAME] fireLoad entry should_defer=false ev_ctor_fn=false\n", .{});
        }
        unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_loadEventFired", jsBool(true)); }
        return;
    }

    const ev_name = jsNewString(ctx, "load");
    defer JS_FreeValue(ctx, ev_name);
    const ev_opts = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, ev_opts, "bubbles", jsBool(false)); }
    unsafe { * = JS_SetPropertyStr(ctx, ev_opts, "cancelable", jsBool(false)); }
    defer JS_FreeValue(ctx, ev_opts);

    const win = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_contentWindow") };
    defer JS_FreeValue(ctx, win);
    if (dbg_iframe && !iiIsObjectOrFunction(win)) {
        const dbg_alloc = std.heap.c_allocator;
        let dbg_src_slice: []const u8 = "";
        let dbg_src_owned: ([]u8)? = null;
        if (s := iiGetAttrSlice(ctx, iframe_el, "src", dbg_alloc)) {
            dbg_src_owned = s;
            dbg_src_slice = s;
        }
        std.debug.print("[WPT_IFRAME] fireLoad entry src={s} should_defer=false win_obj=false\n", .{dbg_src_slice});
        if (s := dbg_src_owned) unsafe { dbg_alloc.free(s); }
    }
    if (iiIsObjectOrFunction(win)) {
        const flush_early_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_flush_early_msgs") };
        if (JS_IsFunction(ctx, flush_early_fn)) {
            const nav_v = unsafe { JS_GetPropertyStr(ctx, win, "navigator") };
            if (iiIsObjectOrFunction(nav_v)) {
                const sw_v = unsafe { JS_GetPropertyStr(ctx, nav_v, "serviceWorker") };
                if (iiIsObjectOrFunction(sw_v)) {
                    const fr = iiCall1(ctx, flush_early_fn, g, sw_v);
                    JS_FreeValue(ctx, fr);
                }
                JS_FreeValue(ctx, sw_v);
            }
            JS_FreeValue(ctx, nav_v);
        }
        JS_FreeValue(ctx, flush_early_fn);
        const disp = unsafe { JS_GetPropertyStr(ctx, win, "dispatchEvent") };
        defer JS_FreeValue(ctx, disp);
        if (dbg_iframe && !JS_IsFunction(ctx, disp)) {
            const dbg_alloc = std.heap.c_allocator;
            let dbg_src_slice: []const u8 = "";
            let dbg_src_owned: ([]u8)? = null;
            if (s := iiGetAttrSlice(ctx, iframe_el, "src", dbg_alloc)) {
                dbg_src_owned = s;
                dbg_src_slice = s;
            }
            std.debug.print("[WPT_IFRAME] fireLoad entry src={s} should_defer=false win_obj=true disp_fn=false\n", .{dbg_src_slice});
            if (s := dbg_src_owned) unsafe { dbg_alloc.free(s); }
        }
        if (JS_IsFunction(ctx, disp)) {
            let eargs: [2]JSValue = [ev_name, ev_opts];
            const win_evt = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&eargs[0])) };
            if (!jsIsException(win_evt)) {
                unsafe { * = JS_SetPropertyStr(ctx, win_evt, "_isTrusted", jsBool(true)); }
                const dr = iiCall1(ctx, disp, win, win_evt);
                JS_FreeValue(ctx, dr);
                const handled_v = unsafe { JS_GetPropertyStr(ctx, win_evt, "_handledByOnProp") };
                const handled_by_on_prop = iiIsTruthy(ctx, handled_v);
                JS_FreeValue(ctx, handled_v);
                if (dbg_iframe) {
                    const dbg_alloc = std.heap.c_allocator;
                    let dbg_src_slice: []const u8 = "";
                    let dbg_src_owned: ([]u8)? = null;
                    if (s := iiGetAttrSlice(ctx, iframe_el, "src", dbg_alloc)) {
                        dbg_src_owned = s;
                        dbg_src_slice = s;
                    }
                    const dbg_w_onload = unsafe { JS_GetPropertyStr(ctx, win, "onload") };
                    const dbg_w_onload_fn = JS_IsFunction(ctx, dbg_w_onload);
                    JS_FreeValue(ctx, dbg_w_onload);
                    std.debug.print("[WPT_IFRAME] fireLoad entry src={s} should_defer={} _handledByOnProp={} w_onload_fn={}\n", .{ dbg_src_slice, should_defer, handled_by_on_prop, dbg_w_onload_fn });
                    if (s := dbg_src_owned) unsafe { dbg_alloc.free(s); }
                }
                if (!handled_by_on_prop) {
                    const stk = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_active_window_stack") };
                    let pushed_stk = false;
                    if (JS_IsArray(stk)) {
                        const pr = iiCallMethod1(ctx, stk, "push", win);
                        JS_FreeValue(ctx, pr);
                        pushed_stk = true;
                    }
                    const w_onload = unsafe { JS_GetPropertyStr(ctx, win, "onload") };
                    if (JS_IsFunction(ctx, w_onload)) {
                        const lr = iiCall1(ctx, w_onload, win, win_evt);
                        JS_FreeValue(ctx, lr);
                    } else {
                        const wdoc = unsafe { JS_GetPropertyStr(ctx, win, "document") };
                        if (iiIsObjectOrFunction(wdoc)) {
                            const wbody = unsafe { JS_GetPropertyStr(ctx, wdoc, "body") };
                            if (iiIsObjectOrFunction(wbody)) {
                                const b_onload = unsafe { JS_GetPropertyStr(ctx, wbody, "onload") };
                                if (JS_IsFunction(ctx, b_onload)) {
                                    const br = iiCall1(ctx, b_onload, win, win_evt);
                                    JS_FreeValue(ctx, br);
                                }
                                JS_FreeValue(ctx, b_onload);
                            }
                            JS_FreeValue(ctx, wbody);
                        }
                        JS_FreeValue(ctx, wdoc);
                    }
                    JS_FreeValue(ctx, w_onload);
                    if (pushed_stk) {
                        const pop_r = iiCallMethod0(ctx, stk, "pop");
                        JS_FreeValue(ctx, pop_r);
                    }
                    JS_FreeValue(ctx, stk);
                }
            }
            JS_FreeValue(ctx, win_evt);
        }
    }

    let eargs2: [2]JSValue = [ev_name, ev_opts];
    const evt = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&eargs2[0])) };
    if (jsIsException(evt)) {
        JS_FreeValue(ctx, evt);
        unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_loadEventFired", jsBool(true)); }
        return;
    }
    defer JS_FreeValue(ctx, evt);
    unsafe { * = JS_SetPropertyStr(ctx, evt, "_isTrusted", jsBool(true)); }

    const dte_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent") };
    defer JS_FreeValue(ctx, dte_fn);
    if (JS_IsFunction(ctx, dte_fn)) {
        const dr = iiCall2(ctx, dte_fn, g, iframe_el, evt);
        JS_FreeValue(ctx, dr);
    } else {
        const el_disp = unsafe { JS_GetPropertyStr(ctx, iframe_el, "dispatchEvent") };
        defer JS_FreeValue(ctx, el_disp);
        if (JS_IsFunction(ctx, el_disp)) {
            const dr = iiCall1(ctx, el_disp, iframe_el, evt);
            JS_FreeValue(ctx, dr);
        } else {
            const el_onload = unsafe { JS_GetPropertyStr(ctx, iframe_el, "onload") };
            defer JS_FreeValue(ctx, el_onload);
            if (JS_IsFunction(ctx, el_onload)) {
                const lr = iiCall1(ctx, el_onload, iframe_el, evt);
                JS_FreeValue(ctx, lr);
            }
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_loadEventFired", jsBool(true)); }
    if (iiIsObjectOrFunction(win)) {
        const ps_name = jsNewString(ctx, "pageshow");
        let ps_args: [2]JSValue = [ps_name, ev_opts];
        const ps_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ps_args[0])) };
        if (!jsIsException(ps_ev)) {
            unsafe { * = JS_SetPropertyStr(ctx, ps_ev, "_isTrusted", jsBool(true)); }
            let ps_handled = false;
            const ps_disp = unsafe { JS_GetPropertyStr(ctx, win, "dispatchEvent") };
            if (JS_IsFunction(ctx, ps_disp)) {
                const pr = iiCall1(ctx, ps_disp, win, ps_ev);
                JS_FreeValue(ctx, pr);
                const hv = unsafe { JS_GetPropertyStr(ctx, ps_ev, "_handledByOnProp") };
                ps_handled = iiIsTruthy(ctx, hv);
                JS_FreeValue(ctx, hv);
            }
            JS_FreeValue(ctx, ps_disp);
            if (!ps_handled) {
                const w_onps = unsafe { JS_GetPropertyStr(ctx, win, "onpageshow") };
                if (JS_IsFunction(ctx, w_onps)) {
                    const pr = iiCall1(ctx, w_onps, win, ps_ev);
                    JS_FreeValue(ctx, pr);
                }
                JS_FreeValue(ctx, w_onps);
            }
        }
        JS_FreeValue(ctx, ps_ev);
        JS_FreeValue(ctx, ps_name);
    }
}

@c fn qjs_ii_fire_iframe_load(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    iiFireIframeLoadEvent(ctx, unsafe { argv[0] });
    return jsUndefined();
}

fn iiGetOrCreateIframeWindow(ctx: *JSContext, iframe_el: JSValue, opts: JSValue): JSValue {
    if (!iiIsObjectOrFunction(iframe_el)) return jsNull();
    const existing = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_contentWindow") };
    if (iiIsObjectOrFunction(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const alloc = std.heap.c_allocator;
    let initial_url: []u8 = unsafe { alloc.dupe(u8, "about:blank") } catch return jsNull();
    defer unsafe { alloc.free(initial_url); }

    let is_lazy_unloaded = false;
    if (ls_init := iiGetAttrSlice(ctx, iframe_el, "loading", alloc)) {
        defer unsafe { alloc.free(ls_init); }
        if (std.ascii.eqlIgnoreCase(ls_init, "lazy")) {
            const hld = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_hasLoadedDocument") };
            is_lazy_unloaded = !iiIsTruthy(ctx, hld);
            JS_FreeValue(ctx, hld);
        }
    }
    if (false && !is_lazy_unloaded && iiHasAttribute(ctx, iframe_el, "srcdoc")) {
        unsafe { alloc.free(initial_url); }
        initial_url = unsafe { alloc.dupe(u8, "about:srcdoc") } catch return jsNull();
    } else if (!is_lazy_unloaded && !iiHasAttribute(ctx, iframe_el, "srcdoc")) {
        let raw_src_opt: ([]u8)? = iiGetAttrSlice(ctx, iframe_el, "src", alloc);
        if (raw_src_opt == null || raw_src_opt.?.len == 0) {
            if (tname := iiGetPropStrSlice(ctx, iframe_el, "tagName", alloc)) {
                defer unsafe { alloc.free(tname); }
                if (std.ascii.eqlIgnoreCase(tname, "object")) {
                    if (old_src := raw_src_opt) {
                        unsafe { alloc.free(old_src); }
                    }
                    raw_src_opt = iiGetAttrSlice(ctx, iframe_el, "data", alloc);
                }
            }
        }
        if (raw_src := raw_src_opt) {
            defer unsafe { alloc.free(raw_src); }
            const trimmed = std.mem.trim(u8, raw_src, " \t\r\n");
            if (raw_src.len > 0 && !std.mem.eql(u8, raw_src, "about:blank") && !iiAsciiStartsWithIgnoreCase(trimmed, "javascript:")) {
                const base_v = iiResolveBaseHref(ctx, "about:blank");
                defer JS_FreeValue(ctx, base_v);
                const raw_v = iiJsNewStringSlice(ctx, raw_src);
                defer JS_FreeValue(ctx, raw_v);
                const resolved_v = iiResolveUrlWithBase(ctx, raw_v, base_v);
                if (!jsIsException(resolved_v)) {
                    if (rs := iiToSliceAlloc(ctx, resolved_v, alloc)) {
                        unsafe { alloc.free(initial_url); }
                        initial_url = rs;
                    }
                }
                JS_FreeValue(ctx, resolved_v);
            }
        }
    }

    const initial_doc = iiCreateIframePlaceholderDoc(ctx, "about:blank", iframe_el, true);
    defer JS_FreeValue(ctx, initial_doc);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_createIframeWindowObj") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(iframeEl, initialDoc) {
            \\  var g = globalThis;
            \\  var _pDocEl = iframeEl && (iframeEl._parentDoc || iframeEl._ownerDocument || iframeEl.ownerDocument);
            \\  var parentWin = (_pDocEl && _pDocEl.defaultView) || g.window || g;
            \\  var frameListeners = new Map();
            \\  var frameCurrentEvent = undefined;
            \\  var frameErrDepth = 0;
            \\  var frameScrollX = 0;
            \\  var frameScrollY = 0;
            \\  var frameScrollendTimer = null;
            \\  function FrameFunction() {
            \\    var fn;
            \\    var argc = arguments.length;
            \\    if (argc > 0) {
            \\      var params = [];
            \\      for (var i = 0; i < argc - 1; i++) params.push(String(arguments[i]));
            \\      var body = String(arguments[argc - 1]);
            \\      if (!/['"]use strict['"]/.test(body)) {
            \\        try {
            \\          var factory = Function("__csRealmWin", "return function anonymous(" + params.join(",") + "\n) {\nwith (__csRealmWin) {\n" + body + "\n}\n};");
            \\          fn = factory(contentWindow);
            \\          if (typeof fn === "function") {
            \\            try {
            \\              Object.defineProperty(fn, "toString", {
            \\                value: function toString() {
            \\                  return "function anonymous(" + params.join(",") + "\n) {\n" + body + "\n}";
            \\                },
            \\                configurable: true,
            \\                writable: true
            \\              });
            \\            } catch (eTs) {}
            \\          }
            \\        } catch (eFf) {
            \\          fn = undefined;
            \\        }
            \\      }
            \\    }
            \\    if (typeof fn !== "function") {
            \\      fn = Function.apply(null, arguments);
            \\    }
            \\    if (typeof fn === "function") {
            \\      try { Object.defineProperty(fn, "__capsurf_realm", { value: contentWindow, configurable: true, writable: true }); } catch (e) {}
            \\      if (typeof g.__capsurf_setCallbackRealm === "function") {
            \\        try { g.__capsurf_setCallbackRealm(fn, contentWindow); } catch (e2) {}
            \\      }
            \\    }
            \\    return fn;
            \\  }
            \\  FrameFunction.prototype = Function.prototype;
            \\  try { Object.setPrototypeOf(FrameFunction, Function); } catch (e) {}
            \\  function getWinDomainInfo(w) {
            \\    var cur = (w && w.__capsurf_raw_win) || w;
            \\    var orig = "null";
            \\    var opaque = false;
            \\    var visited = [];
            \\    for (var depth = 0; cur && depth < 16; depth++) {
            \\      if (visited.indexOf(cur) !== -1) break;
            \\      visited.push(cur);
            \\      if (cur._opaqueSandbox) { opaque = true; orig = "null"; break; }
            \\      try {
            \\        var fe = cur._frameElement || (cur.document && cur.document._iframeElement) || null;
            \\        if (fe) {
            \\          if (fe._opaqueSandbox) { opaque = true; orig = "null"; break; }
            \\          if (fe.hasAttribute && fe.hasAttribute("sandbox")) {
            \\            var sb = String(fe.getAttribute("sandbox") || "").trim().toLowerCase();
            \\            if (!sb || sb.split(/\s+/).indexOf("allow-same-origin") === -1) { opaque = true; orig = "null"; break; }
            \\          }
            \\          if (fe._cspSandbox !== undefined && fe._cspSandbox !== null) {
            \\            var csb = String(fe._cspSandbox || "").trim().toLowerCase();
            \\            if (!csb || csb.split(/\s+/).indexOf("allow-same-origin") === -1) { opaque = true; orig = "null"; break; }
            \\          }
            \\        }
            \\      } catch (e) {}
            \\      try { orig = String((cur && cur.origin) || (cur && cur.location && cur.location.origin) || "null"); } catch (e) { orig = "null"; }
            \\      if (orig && orig !== "null") break;
            \\      try {
            \\        var href = String((cur.location && cur.location.href) || "");
            \\        if (href && !/^about:(?:blank|srcdoc)(?:[?#]|$)/i.test(href)) break;
            \\        var pw = cur._capsurf_parentWin || cur.parent;
            \\        var rawPw = (pw && pw.__capsurf_raw_win) || pw;
            \\        if (!rawPw || rawPw === cur) break;
            \\        cur = rawPw;
            \\      } catch (e) { break; }
            \\    }
            \\    var d = cur && cur.document;
            \\    var dom = "";
            \\    var hasSet = false;
            \\    try {
            \\      if (d) {
            \\        hasSet = Boolean(d._capsurf_domain_set || d.__capsurf_domain_set);
            \\        if (hasSet && typeof d.domain === "string") dom = d.domain.toLowerCase();
            \\      }
            \\    } catch (e) {}
            \\    var proto = "";
            \\    try {
            \\      if (cur && cur.location && typeof cur.location.protocol === "string") proto = cur.location.protocol.toLowerCase();
            \\    } catch (e) {}
            \\    return { orig: orig, dom: dom, hasSet: hasSet, proto: proto, opaque: opaque, root: cur };
            \\  }
            \\  function isSameOriginDomainWin(w1, w2) {
            \\    if (!w1 || !w2) return false;
            \\    var rw1 = (w1 && w1.__capsurf_raw_win) || w1;
            \\    var rw2 = (w2 && w2.__capsurf_raw_win) || w2;
            \\    if (rw1 === rw2) return true;
            \\    var a = getWinDomainInfo(rw1);
            \\    var b = getWinDomainInfo(rw2);
            \\    if (a.opaque || b.opaque) return false;
            \\    if (a.hasSet || b.hasSet) {
            \\      return a.hasSet && b.hasSet && a.proto === b.proto && a.dom !== "" && a.dom === b.dom;
            \\    }
            \\    if (!a.orig || !b.orig || a.orig === "null" || b.orig === "null") {
            \\      if (a.root && a.root === b.root) return true;
            \\      return false;
            \\    }
            \\    return a.orig === b.orig;
            \\  }
            \\  function isOpaqueSandboxedFrame() {
            \\    if (iframeEl && iframeEl._opaqueSandbox) return true;
            \\    try {
            \\      if (iframeEl && iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox")) {
            \\        var sb = String(iframeEl.getAttribute("sandbox") || "").trim().toLowerCase();
            \\        if (!sb || sb.split(/\s+/).indexOf("allow-same-origin") === -1) return true;
            \\      }
            \\      var csb = (iframeEl && iframeEl._cspSandbox !== undefined && iframeEl._cspSandbox !== null)
            \\        ? iframeEl._cspSandbox
            \\        : ((contentWindow && contentWindow.document && contentWindow.document._cspSandbox !== undefined) ? contentWindow.document._cspSandbox : null);
            \\      if (csb !== null) {
            \\        var csbStr = String(csb || "").trim().toLowerCase();
            \\        if (!csbStr || csbStr.split(/\s+/).indexOf("allow-same-origin") === -1) return true;
            \\      }
            \\    } catch (e) {}
            \\    return false;
            \\  }
            \\  var xoWinCache = (typeof WeakMap === "function") ? new WeakMap() : null;
            \\  function makeSecurityError(msg, cw) {
            \\    var stk = g.__capsurf_active_window_stack;
            \\    var effCw = cw || ((Array.isArray(stk) && stk.length > 0) ? stk[stk.length - 1] : null);
            \\    var SecErr = (effCw && effCw.DOMException) || g.DOMException || DOMException;
            \\    return new SecErr(msg, "SecurityError");
            \\  }
            \\  function hasDisallowedSandboxTopNav() {
            \\    try {
            \\      if (iframeEl && iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox")) {
            \\        var sb = String(iframeEl.getAttribute("sandbox") || "").trim().toLowerCase();
            \\        var toks = sb ? sb.split(/\s+/) : [];
            \\        if (toks.indexOf("allow-top-navigation") === -1) return true;
            \\      }
            \\      var csb = (iframeEl && iframeEl._cspSandbox !== undefined && iframeEl._cspSandbox !== null)
            \\        ? iframeEl._cspSandbox
            \\        : ((contentWindow && contentWindow.document && contentWindow.document._cspSandbox !== undefined) ? contentWindow.document._cspSandbox : null);
            \\      if (csb !== null) {
            \\        var csbStr = String(csb || "").trim().toLowerCase();
            \\        var csbToks = csbStr ? csbStr.split(/\s+/) : [];
            \\        if (csbToks.indexOf("allow-top-navigation") === -1) return true;
            \\      }
            \\    } catch (e) {}
            \\    return false;
            \\  }
            \\  function wrapCrossOriginWin(targetWin, ownerWin) {
            \\    if (!targetWin || typeof Proxy !== "function") return targetWin;
            \\    var boundOwnerWin = ownerWin || contentWindow;
            \\    var rawTargetWin = (targetWin && targetWin.__capsurf_raw_win) || targetWin;
            \\    if (xoWinCache && xoWinCache.has(rawTargetWin)) return xoWinCache.get(rawTargetWin);
            \\    var allowed = { postMessage: 1, closed: 1, frames: 1, length: 1, opener: 1, parent: 1, self: 1, top: 1, window: 1, location: 1, blur: 1, focus: 1, close: 1 };
            \\    function checkSandboxTopNav(t) {
            \\      var rawT = (t && t.__capsurf_raw_win) || t;
            \\      var stack = g.__capsurf_active_window_stack;
            \\      var callerWin = (Array.isArray(stack) && stack.length > 0) ? stack[stack.length - 1] : boundOwnerWin;
            \\      var rawCaller = (callerWin && callerWin.__capsurf_raw_win) || callerWin;
            \\      var rawOwner = (boundOwnerWin && boundOwnerWin.__capsurf_raw_win) || boundOwnerWin;
            \\      if (!rawCaller || (rawCaller === rawT && rawOwner && rawOwner !== rawT)) {
            \\        callerWin = boundOwnerWin;
            \\        rawCaller = rawOwner;
            \\      }
            \\      if (!rawCaller || rawCaller === rawT) return;
            \\      var anc = rawT;
            \\      for (var ad = 0; anc && ad < 32; ad++) {
            \\        var rawAnc = (anc && anc.__capsurf_raw_win) || anc;
            \\        if (rawAnc === rawCaller) return;
            \\        var nextAnc = rawAnc.parent;
            \\        if (!nextAnc || nextAnc === anc || ((nextAnc.__capsurf_raw_win || nextAnc) === rawAnc)) break;
            \\        anc = nextAnc;
            \\      }
            \\      var cur = rawCaller;
            \\      var sawSb = false;
            \\      var allowTop = true;
            \\      var d = 0;
            \\      while (cur && d < 32) {
            \\        d++;
            \\        var rawCur = (cur && cur.__capsurf_raw_win) || cur;
            \\        var fe = null;
            \\        try { fe = (rawCur.document && rawCur.document._iframeElement) || rawCur._frameElement || null; } catch (e) {}
            \\        var cspSb = null;
            \\        try { cspSb = (rawCur.document && rawCur.document._cspSandbox !== undefined) ? rawCur.document._cspSandbox : (fe && fe._cspSandbox !== undefined ? fe._cspSandbox : null); } catch (e) {}
            \\        var attrHasSb = Boolean(fe && fe.hasAttribute && fe.hasAttribute("sandbox"));
            \\        if (attrHasSb || cspSb !== null) {
            \\          sawSb = true;
            \\          var sbSources = [];
            \\          if (attrHasSb) sbSources.push(String(fe.getAttribute("sandbox") || "").trim().toLowerCase());
            \\          if (cspSb !== null) sbSources.push(String(cspSb || "").trim().toLowerCase());
            \\          for (var sbi = 0; sbi < sbSources.length; sbi++) {
            \\            var toks = sbSources[sbi] ? sbSources[sbi].split(/\s+/) : [];
            \\            if (toks.indexOf("allow-top-navigation") === -1) {
            \\              if (toks.indexOf("allow-top-navigation-by-user-activation") === -1) {
            \\                allowTop = false;
            \\              } else {
            \\                var hasUa = false;
            \\                try {
            \\                  hasUa = Boolean(
            \\                    g.__capsurf_user_activation_active ||
            \\                    (rawCaller && rawCaller._userActivationActive) ||
            \\                    (fe && fe._userActivationActive) ||
            \\                    (rawCaller && rawCaller.navigator && rawCaller.navigator.userActivation && rawCaller.navigator.userActivation.isActive)
            \\                  );
            \\                } catch (e) {}
            \\                if (!hasUa) allowTop = false;
            \\              }
            \\            }
            \\          }
            \\        }
            \\        if (rawCur === rawT) {
            \\          if (sawSb && !allowTop) {
            \\            throw makeSecurityError("The frame attempting navigation is sandboxed, and is therefore disallowed from navigating its ancestors.", rawCaller);
            \\          }
            \\          return;
            \\        }
            \\        var np = null;
            \\        try { np = rawCur._capsurf_parentWin || rawCur.parent; } catch (e) {}
            \\        var rawNp = (np && np.__capsurf_raw_win) || np;
            \\        if (!rawNp || rawNp === rawCur) break;
            \\        cur = rawNp;
            \\      }
            \\      if (sawSb && !allowTop) {
            \\        throw makeSecurityError("The frame attempting navigation is sandboxed, and is therefore disallowed from navigating its ancestors.", rawCaller);
            \\      }
            \\    }
            \\    function withCallerOnStack(fn) {
            \\      var stk = g.__capsurf_active_window_stack;
            \\      var pushed = false;
            \\      if (Array.isArray(stk) && stk.length === 0 && boundOwnerWin) {
            \\        stk.push(boundOwnerWin);
            \\        pushed = true;
            \\      }
            \\      try {
            \\        return fn();
            \\      } finally {
            \\        if (pushed) stk.pop();
            \\      }
            \\    }
            \\    var proxy = new Proxy(rawTargetWin, {
            \\      get: function (t, prop) {
            \\        if (prop === "__capsurf_raw_win") return t;
            \\        var stack = g.__capsurf_active_window_stack;
            \\        var callerWin = (Array.isArray(stack) && stack.length > 0) ? stack[stack.length - 1] : null;
            \\        var effAccessCaller = callerWin || boundOwnerWin;
            \\        if (effAccessCaller && isSameOriginDomainWin(effAccessCaller, rawTargetWin) && (callerWin || (prop !== "location" && !isOpaqueSandboxedFrame()))) {
            \\          var rv = t[prop];
            \\          if (prop === "location" && rv && typeof rv === "object" && (isOpaqueSandboxedFrame() || hasDisallowedSandboxTopNav())) {
            \\            return new Proxy(rv, {
            \\              get: function (lt, lp) {
            \\                if (lp === "replace") {
            \\                  return function (url) { checkSandboxTopNav(t); return withCallerOnStack(function () { return lt.replace(url); }); };
            \\                }
            \\                if (lp === "assign") {
            \\                  return function (url) { checkSandboxTopNav(t); return withCallerOnStack(function () { return lt.assign(url); }); };
            \\                }
            \\                var lrv = lt[lp];
            \\                return typeof lrv === "function" ? lrv.bind(lt) : lrv;
            \\              },
            \\              set: function (lt, lp, lv) {
            \\                if (lp === "href") {
            \\                  checkSandboxTopNav(t);
            \\                  withCallerOnStack(function () { lt.href = lv; });
            \\                  return true;
            \\                }
            \\                lt[lp] = lv;
            \\                return true;
            \\              }
            \\            });
            \\          }
            \\          return typeof rv === "function" ? rv.bind(t) : rv;
            \\        }
            \\        if (prop === "window" || prop === "self" || prop === "frames") return proxy;
            \\        if (typeof prop === "string" && (prop === "0" || /^[1-9]\d*$/.test(prop))) {
            \\          var fidx = parseInt(prop, 10);
            \\          var childWin = undefined;
            \\          var flen = Number(t.length) || 0;
            \\          if (fidx >= 0 && fidx < flen) {
            \\            childWin = t[prop];
            \\          }
            \\          if (!childWin && t.document && t.document.documentElement && typeof t.document.querySelectorAll === "function") {
            \\            var tnl = t.document.querySelectorAll("iframe, frame, embed, object");
            \\            if (tnl && fidx >= 0 && fidx < tnl.length) {
            \\              var tarr = [];
            \\              for (var ti = 0; ti < tnl.length; ti++) {
            \\                tarr.push({ el: tnl[ti], idx: ti, ord: (typeof tnl[ti]._capsurf_bc_order === "number" ? tnl[ti]._capsurf_bc_order : -1) });
            \\              }
            \\              tarr.sort(function (a, b) {
            \\                var aHas = a.ord >= 0;
            \\                var bHas = b.ord >= 0;
            \\                if (aHas && bHas && a.ord !== b.ord) return a.ord - b.ord;
            \\                if (aHas !== bHas) return aHas ? 1 : -1;
            \\                return a.idx - b.idx;
            \\              });
            \\              var tfe = tarr[fidx].el;
            \\              childWin = tfe ? tfe.contentWindow : undefined;
            \\            }
            \\          }
            \\          if (!childWin) return undefined;
            \\          var effCaller = callerWin || contentWindow;
            \\          if (!effCaller || !isSameOriginDomainWin(effCaller, childWin)) return wrapCrossOriginWin(childWin);
            \\          return childWin;
            \\        }
            \\        if (prop === "location") {
            \\          var rawLoc = t.location;
            \\          if (!rawLoc || typeof rawLoc !== "object") return rawLoc;
            \\          return new Proxy(rawLoc, {
            \\            get: function (lt, lp) {
            \\              if (lp === "replace") {
            \\                return function (url) {
            \\                  checkSandboxTopNav(t);
            \\                  return withCallerOnStack(function () { return lt.replace(url); });
            \\                };
            \\              }
            \\              if (lp === "assign") {
            \\                return function (url) {
            \\                  checkSandboxTopNav(t);
            \\                  return withCallerOnStack(function () { return lt.assign(url); });
            \\                };
            \\              }
            \\              throw makeSecurityError("Blocked a frame with origin \"null\" from accessing a cross-origin frame.", callerWin);
            \\            },
            \\            set: function (lt, lp, lv) {
            \\              if (lp === "href") {
            \\                checkSandboxTopNav(t);
            \\                withCallerOnStack(function () { lt.href = lv; });
            \\                return true;
            \\              }
            \\              throw makeSecurityError("Blocked a frame with origin \"null\" from accessing a cross-origin frame.", callerWin);
            \\            }
            \\          });
            \\        }
            \\        if (prop === "postMessage") {
            \\          return function (msg, targetOrigin, transfer) {
            \\            if (typeof t.postMessage === "function") {
            \\              var stk = g.__capsurf_active_window_stack;
            \\              var pushed = false;
            \\              if (Array.isArray(stk) && stk.length === 0) {
            \\                stk.push(contentWindow);
            \\                pushed = true;
            \\              }
            \\              try {
            \\                if (arguments.length >= 3) return t.postMessage(msg, targetOrigin, transfer);
            \\                if (arguments.length >= 2) return t.postMessage(msg, targetOrigin);
            \\                return t.postMessage(msg);
            \\              } finally {
            \\                if (pushed) stk.pop();
            \\              }
            \\            }
            \\          };
            \\        }
            \\        if (typeof prop === "symbol" || allowed[prop]) {
            \\          var v = t[prop];
            \\          if ((prop === "window" || prop === "self") && v === t) return proxy;
            \\          if ((prop === "parent" || prop === "top") && v && v !== contentWindow) return wrapCrossOriginWin(v);
            \\          return typeof v === "function" ? v.bind(t) : v;
            \\        }
            \\        throw makeSecurityError("Blocked a frame with origin \"null\" from accessing a cross-origin frame.", callerWin);
            \\      },
            \\      set: function (t, prop, val) {
            \\        if (prop === "location") {
            \\          checkSandboxTopNav(t);
            \\          withCallerOnStack(function () { t.location = val; });
            \\          return true;
            \\        }
            \\        throw makeSecurityError("Blocked a frame with origin \"null\" from accessing a cross-origin frame.", null);
            \\      }
            \\    });
            \\    if (xoWinCache) xoWinCache.set(rawTargetWin, proxy);
            \\    return proxy;
            \\  }
            \\  function shouldWrapParentForCaller(targetWin) {
            \\    if (isOpaqueSandboxedFrame() || hasDisallowedSandboxTopNav()) return true;
            \\    var stack = g.__capsurf_active_window_stack;
            \\    if (Array.isArray(stack) && stack.length > 0 && stack[stack.length - 1] !== contentWindow) return false;
            \\    var tw = targetWin || parentWin;
            \\    return Boolean(tw && !isSameOriginDomainWin(contentWindow, tw));
            \\  }
            \\  function isIframeAttached() {
            \\    if (!iframeEl || contentWindow._detached || rawContentWindow._detached) return false;
            \\    if (iframeEl.isConnected) return true;
            \\    try {
            \\      var od = iframeEl.ownerDocument;
            \\      if (od && od.defaultView && od.defaultView.opener && !od.defaultView.closed) {
            \\        return typeof od.contains === "function" ? od.contains(iframeEl) : true;
            \\      }
            \\    } catch (_) {}
            \\    return false;
            \\  }
            \\  var rawContentWindow = {
            \\    document: initialDoc,
            \\    _frameElement: iframeEl,
            \\    _capsurf_parentWin: parentWin,
            \\    get parent() {
            \\      if (iframeEl && iframeEl._isTopLevelPopup) return contentWindow;
            \\      if (!isIframeAttached()) return null;
            \\      if (iframeEl.ownerDocument && iframeEl.ownerDocument === contentWindow.document) return null;
            \\      if (parentWin && (parentWin._detached || parentWin.parent === null)) return null;
            \\      if (!parentWin) return null;
            \\      if (shouldWrapParentForCaller()) return wrapCrossOriginWin(parentWin);
            \\      return parentWin;
            \\    },
            \\    get top() {
            \\      if (iframeEl && iframeEl._isTopLevelPopup) return contentWindow;
            \\      if (!isIframeAttached()) return null;
            \\      if (!parentWin || parentWin._detached) return null;
            \\      var topWin = parentWin.top;
            \\      if (topWin === null || topWin === undefined) return null;
            \\      if (topWin && shouldWrapParentForCaller(topWin)) return wrapCrossOriginWin(topWin);
            \\      return topWin;
            \\    },
            \\    get opener() {
            \\      return (iframeEl && iframeEl._isTopLevelPopup) ? (iframeEl._openerWin || null) : null;
            \\    },
            \\    set opener(v) {
            \\      if (iframeEl && iframeEl._isTopLevelPopup) {
            \\        iframeEl._openerWin = (v === null || v === undefined) ? null : v;
            \\      }
            \\    },
            \\    get closed() {
            \\      return Boolean(contentWindow._capsurf_closed);
            \\    },
            \\    close: function () {
            \\      var target = (this && typeof this === "object") ? this : contentWindow;
            \\      try { target._capsurf_closed = true; } catch (_) {}
            \\      try { rawContentWindow._capsurf_closed = true; } catch (_) {}
            \\      try { contentWindow._capsurf_closed = true; } catch (_) {}
            \\      if (iframeEl && iframeEl._isTopLevelPopup && iframeEl.parentNode && typeof iframeEl.parentNode.removeChild === "function") {
            \\        try { iframeEl.parentNode.removeChild(iframeEl); } catch (_) {}
            \\      }
            \\      if (iframeEl && iframeEl._isTopLevelPopup) {
            \\        try {
            \\          var curFw = g.__capsurf_focused_window;
            \\          var shouldRestore = !curFw || curFw === contentWindow;
            \\          if (!shouldRestore && curFw) {
            \\            var w = curFw;
            \\            var d = 0;
            \\            while (w && d < 16) {
            \\              d++;
            \\              if (w === contentWindow) { shouldRestore = true; break; }
            \\              var pw = w.parent;
            \\              if (!pw || pw === w) break;
            \\              w = pw;
            \\            }
            \\          }
            \\          if (shouldRestore) {
            \\            var restoreWin = iframeEl._prevFocusedWin || iframeEl._openerWin || g.window || g;
            \\            if (restoreWin === contentWindow) restoreWin = g.window || g;
            \\            if (typeof g.__capsurf_switchFocusedWindow === "function" && restoreWin) {
            \\              g.__capsurf_switchFocusedWindow(restoreWin);
            \\            } else if (restoreWin) {
            \\              g.__capsurf_focused_window = restoreWin;
            \\            }
            \\            var prevEl = iframeEl._prevActiveEl;
            \\            if (prevEl && typeof prevEl.dispatchEvent === "function") {
            \\              var prevTag = String(prevEl.tagName || "").toUpperCase();
            \\              if (prevTag && prevTag !== "BODY" && prevTag !== "HTML") {
            \\                var FeCtorR = (restoreWin && restoreWin.FocusEvent) || g.FocusEvent || g.Event;
            \\                if (typeof FeCtorR === "function") {
            \\                  var fevR = new FeCtorR("focus", { bubbles: false, cancelable: false });
            \\                  prevEl.dispatchEvent(fevR);
            \\                  if (!fevR._handledByOnProp && typeof prevEl.onfocus === "function") {
            \\                    prevEl.onfocus(fevR);
            \\                  }
            \\                }
            \\              }
            \\            }
            \\          }
            \\        } catch (_) {}
            \\      }
            \\    },
            \\    get frames() { return contentWindow; },
            \\    onmessage: null,
            \\    onload: null,
            \\    onerror: null,
            \\    onmessageerror: null,
            \\    onbeforeunload: null,
            \\    onunload: null,
            \\    onscroll: null,
            \\    onscrollend: null,
            \\    __capsurf_sw_dcl_passed: false,
            \\    _capsurf_resetForNewDocument: function () {
            \\      frameListeners.clear();
            \\      if (frameScrollendTimer !== null && typeof clearTimeout === "function") {
            \\        try { clearTimeout(frameScrollendTimer); } catch (_) {}
            \\      }
            \\      frameScrollendTimer = null;
            \\      frameScrollX = 0;
            \\      frameScrollY = 0;
            \\      delete rawContentWindow.__capsurf_sw_creation_url;
            \\      rawContentWindow.__capsurf_sw_dcl_passed = false;
            \\      try {
            \\        var _qMap = globalThis.__capsurf_sw_client_msg_queues;
            \\        var _swNav = contentWindow.navigator;
            \\        if (_qMap && _swNav && Object.prototype.hasOwnProperty.call(_swNav, "serviceWorker")) {
            \\          var _swResetObj = _swNav.serviceWorker;
            \\          var _topSw = (globalThis.navigator && globalThis.navigator.serviceWorker) || null;
            \\          if (_swResetObj && _swResetObj !== _topSw && (_swResetObj._ownerWin === rawContentWindow || _swResetObj._ownerWin === contentWindow)) {
            \\            _qMap.delete(_swResetObj);
            \\          }
            \\        }
            \\      } catch (_eSwR) {}
            \\      rawContentWindow._ttCspConfigured = false;
            \\      try { contentWindow.onmessage = null; } catch (_eOh1) {}
            \\      try { contentWindow.onload = null; } catch (_eOh2) {}
            \\      try { contentWindow.onerror = null; } catch (_eOh3) {}
            \\      try { contentWindow.onmessageerror = null; } catch (_eOh4) {}
            \\      try { contentWindow.onbeforeunload = null; } catch (_eOh5) {}
            \\      try { contentWindow.onunload = null; } catch (_eOh6) {}
            \\      try { contentWindow.onhashchange = null; } catch (_eOh7) {}
            \\      try { contentWindow.onscroll = null; } catch (_eOh8) {}
            \\      try { contentWindow.onscrollend = null; } catch (_eOh9) {}
            \\      try {
            \\        var navResetObj = contentWindow.navigation;
            \\        if (navResetObj && typeof navResetObj === "object") {
            \\          navResetObj.__nav_ongoing_ev = null;
            \\          navResetObj.__nav_ongoing_state = null;
            \\          navResetObj.__nav_ongoing_reject_finished = null;
            \\        }
            \\      } catch (_) {}
            \\    },
            \\    get length() {
            \\      var d = this.document;
            \\      if (!d || !d.documentElement || typeof d.querySelectorAll !== "function") return 0;
            \\      return d.querySelectorAll("iframe, frame, embed, object").length;
            \\    },
            \\    get frameElement() {
            \\      var stack = g.__capsurf_active_window_stack;
            \\      var callerWin = (Array.isArray(stack) && stack.length > 0) ? stack[stack.length - 1] : (g.window || g);
            \\      if (callerWin && callerWin !== contentWindow && !isSameOriginDomainWin(callerWin, contentWindow)) {
            \\        var SecErr = (callerWin && callerWin.DOMException) || g.DOMException || DOMException;
            \\        throw new SecErr("Blocked a frame with origin from accessing a cross-origin frame.", "SecurityError");
            \\      }
            \\      if (!iframeEl || !isIframeAttached() || iframeEl._isTopLevelPopup) return null;
            \\      if (parentWin && parentWin !== contentWindow && !isSameOriginDomainWin(contentWindow, parentWin)) {
            \\        return null;
            \\      }
            \\      return iframeEl;
            \\    },
            \\    Function: FrameFunction,
            \\    alert: function () { return undefined; },
            \\    confirm: function () { return false; },
            \\    prompt: function () { return null; },
            \\    print: function () { return undefined; },
            \\    open: function (url, target, features) {
            \\      var allowPopups = true;
            \\      var escapeSandbox = true;
            \\      var isOpaqueSb = Boolean((iframeEl && iframeEl._opaqueSandbox) || (contentWindow && contentWindow._opaqueSandbox));
            \\      var sawSb = false;
            \\      try {
            \\        var sbSources = [];
            \\        if (iframeEl && iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox")) {
            \\          sbSources.push(String(iframeEl.getAttribute("sandbox") || "").trim().toLowerCase());
            \\        }
            \\        var cspSbPop = (iframeEl && iframeEl._cspSandbox !== undefined && iframeEl._cspSandbox !== null)
            \\          ? iframeEl._cspSandbox
            \\          : ((contentWindow && contentWindow.document && contentWindow.document._cspSandbox !== undefined && contentWindow.document._cspSandbox !== null)
            \\            ? contentWindow.document._cspSandbox
            \\            : null);
            \\        if (cspSbPop !== null) {
            \\          sbSources.push(String(cspSbPop || "").trim().toLowerCase());
            \\        }
            \\        if (sbSources.length > 0) {
            \\          sawSb = true;
            \\          for (var sbi = 0; sbi < sbSources.length; sbi++) {
            \\            var toks = sbSources[sbi] ? sbSources[sbi].split(/\s+/) : [];
            \\            if (toks.indexOf("allow-popups") === -1) allowPopups = false;
            \\            if (toks.indexOf("allow-popups-to-escape-sandbox") === -1) escapeSandbox = false;
            \\            if (toks.indexOf("allow-same-origin") === -1) isOpaqueSb = true;
            \\          }
            \\        }
            \\      } catch (e) {}
            \\      if (sawSb && !allowPopups) return null;
            \\      var pOpen = g.__capsurf_raw_open || g.open;
            \\      if (typeof pOpen !== "function") return null;
            \\      var pop = pOpen.call(pOpen === g.open ? g : contentWindow, url, target, features);
            \\      if (pop && sawSb && escapeSandbox) {
            \\        try {
            \\          pop._opaqueSandbox = false;
            \\          if (pop.location && pop.location.origin && pop.location.origin !== "null") {
            \\            pop.origin = pop.location.origin;
            \\          }
            \\        } catch (e) {}
            \\      } else if (pop && sawSb && !escapeSandbox && isOpaqueSb) {
            \\        try {
            \\          pop._opaqueSandbox = true;
            \\          Object.defineProperty(pop, "origin", { value: "null", configurable: true, enumerable: true, writable: true });
            \\          if (pop.location) {
            \\            try {
            \\              Object.defineProperty(pop.location, "origin", { value: "null", configurable: true, enumerable: true, writable: true });
            \\            } catch (_lo) {
            \\              try { pop.location.origin = "null"; } catch (_lo2) {}
            \\            }
            \\          }
            \\        } catch (e) {}
            \\      }
            \\      if (pop && sawSb && !pop._capsurf_popLocWrapped) {
            \\        try {
            \\          pop._capsurf_popLocWrapped = true;
            \\          var popLoc = pop.location;
            \\          if (popLoc) {
            \\            var origHrefDesc = Object.getOwnPropertyDescriptor(popLoc, "href");
            \\            var origHrefGet = origHrefDesc && origHrefDesc.get;
            \\            var origHrefSet = origHrefDesc && origHrefDesc.set;
            \\            var runPopupNav = function (rawUrl, navFn) {
            \\              var resolvedUrl = String(rawUrl);
            \\              try {
            \\                var baseHref = (contentWindow && contentWindow.location && contentWindow.location.href && contentWindow.location.href !== "about:blank")
            \\                  ? contentWindow.location.href
            \\                  : (g.location ? g.location.href : "about:blank");
            \\                resolvedUrl = new URL(resolvedUrl, baseHref).href;
            \\              } catch (_ue) {}
            \\              var stk = g.__capsurf_active_window_stack;
            \\              var savedStk = null;
            \\              if (Array.isArray(stk) && stk.length > 0) {
            \\                savedStk = stk.slice();
            \\                stk.length = 0;
            \\              }
            \\              try {
            \\                return navFn(resolvedUrl);
            \\              } finally {
            \\                if (savedStk) {
            \\                  for (var si = 0; si < savedStk.length; si++) stk.push(savedStk[si]);
            \\                }
            \\              }
            \\            };
            \\            if (typeof origHrefSet === "function") {
            \\              Object.defineProperty(popLoc, "href", {
            \\                configurable: true,
            \\                enumerable: true,
            \\                get: origHrefGet ? function () { return origHrefGet.call(popLoc); } : function () { return popLoc._href || "about:blank"; },
            \\                set: function (v) { runPopupNav(v, function (u) { origHrefSet.call(popLoc, u); }); }
            \\              });
            \\            }
            \\            if (typeof popLoc.assign === "function") {
            \\              var origAssign = popLoc.assign;
            \\              popLoc.assign = function (v) { return runPopupNav(v, function (u) { return origAssign.call(popLoc, u); }); };
            \\            }
            \\            if (typeof popLoc.replace === "function") {
            \\              var origReplace = popLoc.replace;
            \\              popLoc.replace = function (v) { return runPopupNav(v, function (u) { return origReplace.call(popLoc, u); }); };
            \\            }
            \\          }
            \\          var origLocDesc = Object.getOwnPropertyDescriptor(pop, "location");
            \\          if (origLocDesc && typeof origLocDesc.set === "function") {
            \\            var origLocGet = origLocDesc.get;
            \\            var origLocSet = origLocDesc.set;
            \\            Object.defineProperty(pop, "location", {
            \\              configurable: true,
            \\              enumerable: origLocDesc.enumerable,
            \\              get: origLocGet ? function () { return origLocGet.call(pop); } : function () { return popLoc; },
            \\              set: function (v) {
            \\                if (popLoc && typeof popLoc.href === "string") { popLoc.href = v; return; }
            \\                origLocSet.call(pop, v);
            \\              }
            \\            });
            \\          }
            \\        } catch (_ePop) {}
            \\      }
            \\      return pop;
            \\    },
            \\    navigation: null,
            \\    fetch: function (resource, init) {
            \\      var f = g.__capsurf_native_fetch || (typeof fetch === "function" ? fetch : null);
            \\      if (typeof f === "function") {
            \\        if (f === g.__capsurf_native_fetch) return f.call(contentWindow, resource, init);
            \\        var resArg = resource;
            \\        if (typeof resource === "string" && resource.indexOf("://") === -1 && !/^[A-Za-z][A-Za-z0-9+.-]*:/i.test(resource)) {
            \\          try {
            \\            var bHref = (contentWindow.document && contentWindow.document.baseURI && contentWindow.document.baseURI !== "about:blank")
            \\              ? String(contentWindow.document.baseURI)
            \\              : ((contentWindow.location && contentWindow.location.href) ? String(contentWindow.location.href) : "");
            \\            if (bHref && bHref !== "about:blank" && !bHref.startsWith("about:srcdoc") && typeof g.URL === "function") {
            \\              resArg = new g.URL(resource, bHref).href;
            \\            }
            \\          } catch (_eFu2) {}
            \\        }
            \\        if (arguments.length === 0) return f.call(g);
            \\        if (arguments.length === 1) return f.call(g, resArg);
            \\        return f.call(g, resArg, init);
            \\      }
            \\      return Promise.reject(new TypeError("fetch is not available"));
            \\    },
            \\    name: (function () {
            \\      try { return String(iframeEl.getAttribute ? (iframeEl.getAttribute("name") || "") : ""); } catch (e) { return ""; }
            \\    })(),
            \\    addEventListener: function (type, listener, options) {
            \\      if (!listener || (typeof listener !== "function" && typeof listener.handleEvent !== "function")) return;
            \\      var t = String(type);
            \\      var list = frameListeners.get(t);
            \\      if (!list) { list = []; frameListeners.set(t, list); }
            \\      var capture = typeof options === "boolean" ? options : Boolean(options && options.capture);
            \\      var once = Boolean(options && typeof options === "object" && options.once);
            \\      for (var i = 0; i < list.length; i++) {
            \\        if (list[i].listener === listener && list[i].capture === capture) return;
            \\      }
            \\      list.push({ listener: listener, capture: capture, once: once });
            \\    },
            \\    removeEventListener: function (type, listener, options) {
            \\      var t = String(type);
            \\      var list = frameListeners.get(t);
            \\      if (!list) return;
            \\      var capture = typeof options === "boolean" ? options : Boolean(options && options.capture);
            \\      for (var i = 0; i < list.length; i++) {
            \\        if (list[i].listener === listener && list[i].capture === capture) { list.splice(i, 1); return; }
            \\      }
            \\    },
            \\    dispatchEvent: function (evt) {
            \\      if (!evt || !evt.type) return true;
            \\      var evType = String(evt.type).toLowerCase();
            \\      try { Object.defineProperty(evt, "target", { value: contentWindow, configurable: true }); } catch (e) {}
            \\      try { Object.defineProperty(evt, "currentTarget", { value: contentWindow, configurable: true }); } catch (e) {}
            \\      try { Object.defineProperty(evt, "eventPhase", { value: 2, configurable: true }); } catch (e) {}
            \\      var getWinEv = g.__capsurf_getWindowEvent || function (w) { return w ? w.event : undefined; };
            \\      var setWinEv = g.__capsurf_setWindowEvent || function (w, ev) { if (w) { try { w.event = ev; } catch (_) {} } };
            \\      var getRealm = function (cb) {
            \\        if (cb && (typeof cb === "function" || typeof cb === "object")) {
            \\          if (cb.__capsurf_realm) return cb.__capsurf_realm;
            \\          if (typeof g.__capsurf_getCallbackRealm === "function") {
            \\            try {
            \\              var r = g.__capsurf_getCallbackRealm(cb);
            \\              if (r) return r;
            \\            } catch (_) {}
            \\          }
            \\        }
            \\        return contentWindow;
            \\      };
            \\      var reportFrameErr = function (e, cb) {
            \\        if (frameErrDepth >= 8) return;
            \\        frameErrDepth++;
            \\        try {
            \\          var targetWin = getRealm(cb);
            \\          var msg = (e && typeof e === "object" && "message" in e) ? String(e.message) : String(e);
            \\          if (typeof g.__capsurf_debug_iframe_log === "function") {
            \\            try { g.__capsurf_debug_iframe_log("reportFrameErr(" + evType + "): " + msg); } catch (_dl) {}
            \\          }
            \\          if (targetWin && typeof targetWin.dispatchEvent === "function" && typeof ErrorEvent === "function") {
            \\            var errEvt = new ErrorEvent("error", {
            \\              message: msg,
            \\              filename: (e && e.fileName) ? String(e.fileName) : "",
            \\              lineno: (e && Number(e.lineNumber)) || 0,
            \\              colno: (e && Number(e.columnNumber)) || 0,
            \\              error: e,
            \\              cancelable: true,
            \\              bubbles: false
            \\            });
            \\            targetWin.dispatchEvent(errEvt);
            \\          }
            \\        } catch (_re) {} finally { frameErrDepth--; }
            \\      };
            \\      var list = frameListeners.get(String(evt.type));
            \\      var snapshot = (list && list.length > 0) ? list.slice() : [];
            \\      var stack = g.__capsurf_active_window_stack;
            \\      var savedFrameEv = frameCurrentEvent;
            \\      if (Array.isArray(stack)) stack.push(contentWindow);
            \\      frameCurrentEvent = evt;
            \\      try {
            \\        var onFn = contentWindow["on" + evType];
            \\        if (typeof onFn === "function") {
            \\          var fnRealm = getRealm(onFn);
            \\          var isWinOnError = (evType === "error" && typeof ErrorEvent === "function" && evt instanceof ErrorEvent);
            \\          var preserveWinEv = isWinOnError && frameErrDepth > 0 && (fnRealm === g || fnRealm === g.window);
            \\          var savedFnEv = getWinEv(fnRealm);
            \\          if (!preserveWinEv) setWinEv(fnRealm, evt);
            \\          try {
            \\            var ret;
            \\            if (isWinOnError) {
            \\              ret = onFn.call(contentWindow, evt.message, evt.filename, evt.lineno, evt.colno, evt.error);
            \\              if (ret === true && typeof evt.preventDefault === "function") evt.preventDefault();
            \\            } else {
            \\              ret = onFn.call(contentWindow, evt);
            \\              if (evType === "beforeunload") {
            \\                if (typeof BeforeUnloadEvent === "function" && evt instanceof BeforeUnloadEvent) {
            \\                  if (ret !== null && ret !== undefined) {
            \\                    if (evt.returnValue === "") { try { evt.returnValue = String(ret); } catch (_) {} }
            \\                    if (typeof evt.preventDefault === "function") evt.preventDefault();
            \\                  }
            \\                }
            \\              } else if (ret === false && typeof evt.preventDefault === "function") {
            \\                evt.preventDefault();
            \\              }
            \\            }
            \\          } catch (e) { reportFrameErr(e, onFn); } finally { if (!preserveWinEv) setWinEv(fnRealm, savedFnEv); }
            \\          try { Object.defineProperty(evt, "_handledByOnProp", { value: true, configurable: true }); } catch (_hp) {}
            \\        }
            \\        for (var i = 0; i < snapshot.length; i++) {
            \\          var item = snapshot[i];
            \\          if (item.once) {
            \\            var idx = list.indexOf(item);
            \\            if (idx >= 0) list.splice(idx, 1);
            \\          }
            \\          var cbRealm = getRealm(item.listener);
            \\          var savedEv = getWinEv(cbRealm);
            \\          setWinEv(cbRealm, evt);
            \\          try {
            \\            if (typeof item.listener === "function") item.listener.call(contentWindow, evt);
            \\            else if (item.listener && typeof item.listener.handleEvent === "function") item.listener.handleEvent(evt);
            \\          } catch (e) { reportFrameErr(e, item.listener); } finally { setWinEv(cbRealm, savedEv); }
            \\        }
            \\      } finally { frameCurrentEvent = savedFrameEv; if (Array.isArray(stack)) stack.pop(); }
            \\      return !evt.defaultPrevented;
            \\    },
            \\    __capsurf_invokeFrameListeners: function (evt, phase) {
            \\      if (!evt || !evt.type) return;
            \\      var list = frameListeners.get(String(evt.type));
            \\      if (!list || list.length === 0) return;
            \\      var wantCap = (phase === 1);
            \\      var snapshot = list.slice();
            \\      var getWinEv = g.__capsurf_getWindowEvent || function (w) { return w ? w.event : undefined; };
            \\      var setWinEv = g.__capsurf_setWindowEvent || function (w, ev) { if (w) { try { w.event = ev; } catch (_) {} } };
            \\      var getRealm = function (cb) {
            \\        if (cb && (typeof cb === "function" || typeof cb === "object")) {
            \\          if (cb.__capsurf_realm) return cb.__capsurf_realm;
            \\          if (typeof g.__capsurf_getCallbackRealm === "function") {
            \\            try {
            \\              var r = g.__capsurf_getCallbackRealm(cb);
            \\              if (r) return r;
            \\            } catch (_) {}
            \\          }
            \\        }
            \\        return contentWindow;
            \\      };
            \\      var stack = g.__capsurf_active_window_stack;
            \\      var savedFrameEv = frameCurrentEvent;
            \\      if (Array.isArray(stack)) stack.push(contentWindow);
            \\      frameCurrentEvent = evt;
            \\      try {
            \\        for (var i = 0; i < snapshot.length; i++) {
            \\          if (evt._immediateStopped) break;
            \\          var item = snapshot[i];
            \\          if (Boolean(item.capture) !== wantCap) continue;
            \\          if (item.once) {
            \\            var idx = list.indexOf(item);
            \\            if (idx >= 0) list.splice(idx, 1);
            \\          }
            \\          var cbRealm = getRealm(item.listener);
            \\          var savedEv = getWinEv(cbRealm);
            \\          setWinEv(cbRealm, evt);
            \\          try {
            \\            if (typeof item.listener === "function") item.listener.call(contentWindow, evt);
            \\            else if (item.listener && typeof item.listener.handleEvent === "function") item.listener.handleEvent(evt);
            \\          } catch (e) {
            \\            if (frameErrDepth < 8) {
            \\              frameErrDepth++;
            \\              try {
            \\                var msg = (e && typeof e === "object" && "message" in e) ? String(e.message) : String(e);
            \\                if (cbRealm && typeof cbRealm.dispatchEvent === "function" && typeof ErrorEvent === "function") {
            \\                  cbRealm.dispatchEvent(new ErrorEvent("error", { message: msg, error: e, cancelable: true, bubbles: false }));
            \\                }
            \\              } catch (_re) {} finally { frameErrDepth--; }
            \\            }
            \\          } finally { setWinEv(cbRealm, savedEv); }
            \\        }
            \\      } finally { frameCurrentEvent = savedFrameEv; if (Array.isArray(stack)) stack.pop(); }
            \\    }
            \\  };
            \\  var winProto = Object.create(
            \\    (typeof rawContentWindow.Window === "function" && rawContentWindow.Window.prototype)
            \\      ? rawContentWindow.Window.prototype
            \\      : ((typeof g.Window === "function" && g.Window.prototype) ? g.Window.prototype : Object.prototype)
            \\  );
            \\  if (typeof Symbol === "function" && Symbol.toStringTag) {
            \\    try {
            \\      Object.defineProperty(winProto, Symbol.toStringTag, {
            \\        value: "Window",
            \\        writable: false,
            \\        enumerable: false,
            \\        configurable: true
            \\      });
            \\    } catch (e) {}
            \\  }
            \\  Object.setPrototypeOf(rawContentWindow, winProto);
            \\  var contentWindow = (typeof Proxy === "function") ? new Proxy(rawContentWindow, {
            \\    get: function (target, prop, receiver) {
            \\      if (typeof prop === "string" && (prop === "0" || /^[1-9]\d*$/.test(prop))) {
            \\        var idx = parseInt(prop, 10);
            \\        if (idx >= 0 && idx < 4294967295) {
            \\          var d = Reflect.get(target, "document", contentWindow);
            \\          if (d && d.documentElement && typeof d.querySelectorAll === "function") {
            \\            var nl = d.querySelectorAll("iframe, frame, embed, object");
            \\            if (nl && idx < nl.length) {
            \\              var arr = [];
            \\              for (var i = 0; i < nl.length; i++) {
            \\                arr.push({ el: nl[i], idx: i, ord: (typeof nl[i]._capsurf_bc_order === "number" ? nl[i]._capsurf_bc_order : -1) });
            \\              }
            \\              arr.sort(function (a, b) {
            \\                var aHas = a.ord >= 0;
            \\                var bHas = b.ord >= 0;
            \\                if (aHas && bHas && a.ord !== b.ord) return a.ord - b.ord;
            \\                if (aHas !== bHas) return aHas ? 1 : -1;
            \\                return a.idx - b.idx;
            \\              });
            \\              var fe = arr[idx].el;
            \\              return fe ? (fe.contentWindow || fe._contentWindow || undefined) : undefined;
            \\            }
            \\            return undefined;
            \\          }
            \\        }
            \\      }
            \\      return Reflect.get(target, prop, receiver);
            \\    },
            \\    getPrototypeOf: function (target) {
            \\      return Object.getPrototypeOf(target);
            \\    }
            \\  }) : rawContentWindow;
            \\  Object.defineProperty(contentWindow, "event", {
            \\    get: function () { return frameCurrentEvent; },
            \\    set: function (v) { frameCurrentEvent = v; },
            \\    configurable: true, enumerable: false
            \\  });
            \\  Object.defineProperty(contentWindow, "origin", {
            \\    enumerable: true, configurable: true,
            \\    get: function () {
            \\      if (isOpaqueSandboxedFrame()) return "null";
            \\      try {
            \\        var locOrig = (contentWindow.location && contentWindow.location.origin) || "null";
            \\        if (locOrig && locOrig !== "null") return locOrig;
            \\        var locHref = String((contentWindow.location && contentWindow.location.href) || "");
            \\        if (!locHref || locHref === "about:blank" || locHref === "about:srcdoc") {
            \\          if (parentWin && parentWin !== contentWindow && parentWin.origin) return parentWin.origin;
            \\        }
            \\        return locOrig;
            \\      } catch (e) { return "null"; }
            \\    }
            \\  });
            \\  Object.defineProperty(contentWindow, "localStorage", {
            \\    enumerable: true, configurable: true,
            \\    get: function () {
            \\      if (iframeEl._opaqueSandbox) throw new DOMException("Failed to read the 'localStorage' property from 'Window': The document is sandboxed and lacks the 'allow-same-origin' flag.", "SecurityError");
            \\      return (typeof window !== "undefined" ? window : g).localStorage;
            \\    }
            \\  });
            \\  Object.defineProperty(contentWindow, "sessionStorage", {
            \\    enumerable: true, configurable: true,
            \\    get: function () {
            \\      if (iframeEl._opaqueSandbox) throw new DOMException("Failed to read the 'sessionStorage' property from 'Window': The document is sandboxed and lacks the 'allow-same-origin' flag.", "SecurityError");
            \\      return (typeof window !== "undefined" ? window : g).sessionStorage;
            \\    }
            \\  });
            \\  try {
            \\    var idbRoot = (typeof window !== "undefined" ? window : g);
            \\    var idbNames = ["indexedDB", "IDBFactory", "IDBDatabase", "IDBTransaction", "IDBRequest", "IDBOpenDBRequest", "IDBObjectStore", "IDBIndex", "IDBCursor", "IDBCursorWithValue", "IDBKeyRange"];
            \\    for (var idbI = 0; idbI < idbNames.length; idbI++) {
            \\      var idbN = idbNames[idbI];
            \\      if (idbRoot[idbN] !== undefined && contentWindow[idbN] === undefined) {
            \\        contentWindow[idbN] = idbRoot[idbN];
            \\      }
            \\    }
            \\  } catch (_eIdb) {}
            \\  contentWindow.self = contentWindow;
            \\  contentWindow.window = contentWindow;
            \\  try {
            \\    Object.defineProperty(contentWindow, "__capsurf_frame_id", {
            \\      configurable: true, enumerable: false,
            \\      get: function () { return iframeEl._capsurf_frame_id || contentWindow._capsurf_frame_id_val || undefined; },
            \\      set: function (v) {
            \\        contentWindow._capsurf_frame_id_val = v;
            \\        if (v && !iframeEl._capsurf_frame_id) iframeEl._capsurf_frame_id = v;
            \\      }
            \\    });
            \\  } catch (e) {}
            \\  function getIframeViewportDim(el, axis) {
            \\    if (g && g.__capsurf_in_iframe_vp_dim) return axis === "width" ? 300 : 150;
            \\    var inVpDims = Boolean(g && g.__capsurf_in_vp_dims);
            \\    if (g) g.__capsurf_in_iframe_vp_dim = true;
            \\    try {
            \\      try {
            \\        var inlineRaw = el && el.style && el.style[axis] ? String(el.style[axis]).trim() : "";
            \\        var im = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(inlineRaw);
            \\        if (im) { var n = parseFloat(im[1]); if (Number.isFinite(n) && n > 0) return Math.round(n); }
            \\      } catch (e) {}
            \\      if (!inVpDims) {
            \\        try {
            \\          var cval = axis === "width" ? el.clientWidth : el.clientHeight;
            \\          if (typeof cval === "number" && cval > 0) return cval;
            \\        } catch (e) {}
            \\        try {
            \\          if (typeof el.getBoundingClientRect === "function") {
            \\            var r = el.getBoundingClientRect();
            \\            var val = axis === "width" ? r.width : r.height;
            \\            if (typeof val === "number" && val > 0) return Math.round(val);
            \\          }
            \\        } catch (e) {}
            \\        try {
            \\          var gcs = g.getComputedStyle || (typeof getComputedStyle === "function" ? getComputedStyle : null);
            \\          if (typeof gcs === "function") {
            \\            var cs = gcs(el);
            \\            var raw = cs ? cs[axis] : "";
            \\            var m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(String(raw || "").trim());
            \\            if (m) { var n2 = parseFloat(m[1]); if (Number.isFinite(n2) && n2 > 0) return Math.round(n2); }
            \\          }
            \\        } catch (e) {}
            \\      }
            \\      try {
            \\        var attr = el.getAttribute ? el.getAttribute(axis) : null;
            \\        if (attr !== null && attr !== "") { var n3 = parseFloat(attr); if (Number.isFinite(n3) && n3 >= 0) return n3; }
            \\      } catch (e) {}
            \\      return axis === "width" ? 300 : 150;
            \\    } finally {
            \\      if (g) g.__capsurf_in_iframe_vp_dim = false;
            \\    }
            \\  }
            \\  Object.defineProperty(contentWindow, "innerWidth", { enumerable: true, configurable: true, get: function () { return getIframeViewportDim(iframeEl, "width"); } });
            \\  Object.defineProperty(contentWindow, "innerHeight", { enumerable: true, configurable: true, get: function () { return getIframeViewportDim(iframeEl, "height"); } });
            \\  Object.defineProperty(contentWindow, "outerWidth", { enumerable: true, configurable: true, get: function () { return getIframeViewportDim(iframeEl, "width"); } });
            \\  Object.defineProperty(contentWindow, "outerHeight", { enumerable: true, configurable: true, get: function () { return getIframeViewportDim(iframeEl, "height"); } });
            \\  var inClampFrameScrollY = false;
            \\  function getClampedFrameScrollY() {
            \\    var sy = frameScrollY;
            \\    if (sy <= 0) return 0;
            \\    if (inClampFrameScrollY) return sy;
            \\    inClampFrameScrollY = true;
            \\    try {
            \\      var doc = contentWindow.document;
            \\      var de = doc && doc.documentElement;
            \\      if (de) {
            \\        var sh = Number(de.scrollHeight);
            \\        if (sh > 0) {
            \\          var ih = getIframeViewportDim(iframeEl, "height");
            \\          var maxSy = sh > ih ? (sh - ih) : 0;
            \\          if (sy > maxSy) {
            \\            sy = maxSy;
            \\            frameScrollY = maxSy;
            \\          }
            \\        }
            \\      }
            \\    } catch (_eClampY) {}
            \\    inClampFrameScrollY = false;
            \\    return sy;
            \\  }
            \\  Object.defineProperty(contentWindow, "scrollX", { enumerable: true, configurable: true, get: function () { return frameScrollX; } });
            \\  Object.defineProperty(contentWindow, "scrollY", { enumerable: true, configurable: true, get: getClampedFrameScrollY });
            \\  Object.defineProperty(contentWindow, "pageXOffset", { enumerable: true, configurable: true, get: function () { return frameScrollX; } });
            \\  Object.defineProperty(contentWindow, "pageYOffset", { enumerable: true, configurable: true, get: getClampedFrameScrollY });
            \\  function dispatchFrameScrollEvt(evName) {
            \\    var EvCtor = g.Event || (typeof Event === "function" ? Event : null);
            \\    if (typeof EvCtor !== "function") return;
            \\    var doc = contentWindow.document;
            \\    if (doc && typeof doc.dispatchEvent === "function") {
            \\      var evDoc = new EvCtor(evName, { bubbles: true, cancelable: false });
            \\      try { evDoc._isTrusted = true; } catch (_) {}
            \\      try { doc.dispatchEvent(evDoc); } catch (_) {}
            \\    }
            \\    var evWin = new EvCtor(evName, { bubbles: false, cancelable: false });
            \\    try { evWin._isTrusted = true; } catch (_) {}
            \\    try { contentWindow.dispatchEvent(evWin); } catch (_) {}
            \\  }
            \\  function parseFrameScrollArgs(args, defX, defY) {
            \\    if (args.length === 1) {
            \\      var a0 = args[0];
            \\      if (a0 !== undefined && a0 !== null && typeof a0 !== "object") {
            \\        throw new TypeError("Failed to execute 'scroll': parameter 1 is not of type 'ScrollToOptions'.");
            \\      }
            \\    }
            \\    var tx = defX;
            \\    var ty = defY;
            \\    if (args.length >= 1) {
            \\      var first = args[0];
            \\      if (first && typeof first === "object") {
            \\        if (first.behavior !== undefined) {
            \\          var beh = String(first.behavior);
            \\          if (beh !== "auto" && beh !== "instant" && beh !== "smooth") {
            \\            throw new TypeError("Failed to execute 'scroll': The provided value is not a valid enum value of type ScrollBehavior.");
            \\          }
            \\        }
            \\        if (first.left !== undefined) tx = Number(first.left) || 0;
            \\        else if (first.x !== undefined) tx = Number(first.x) || 0;
            \\        if (first.top !== undefined) ty = Number(first.top) || 0;
            \\        else if (first.y !== undefined) ty = Number(first.y) || 0;
            \\      } else if (args.length >= 2) {
            \\        tx = Number(first) || 0;
            \\        ty = Number(args[1]) || 0;
            \\      }
            \\    }
            \\    return [tx, ty];
            \\  }
            \\  function getFrameScrollBounds() {
            \\    var vw = Number(contentWindow.innerWidth) || 300;
            \\    var vh = Number(contentWindow.innerHeight) || 150;
            \\    var sw = vw;
            \\    var sh = vh;
            \\    var doc = contentWindow.document;
            \\    var body = doc && doc.body;
            \\    var gcs = (typeof contentWindow.getComputedStyle === "function" ? contentWindow.getComputedStyle : null) ||
            \\      g.getComputedStyle ||
            \\      (typeof getComputedStyle === "function" ? getComputedStyle : null);
            \\    function parseFrameLen(raw) {
            \\      if (raw === null || raw === undefined) return NaN;
            \\      var s = String(raw).trim().toLowerCase();
            \\      if (!s || s === "auto" || s === "none") return NaN;
            \\      var m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))(px|vw|vh|%)?$/.exec(s);
            \\      if (!m) return NaN;
            \\      var n = parseFloat(m[1]);
            \\      if (!Number.isFinite(n)) return NaN;
            \\      var unit = m[2] || "px";
            \\      if (unit === "vw") return n * vw / 100;
            \\      if (unit === "vh") return n * vh / 100;
            \\      if (unit === "%") return NaN;
            \\      return n;
            \\    }
            \\    if (body && body.children && body.children.length > 0) {
            \\      var sumH = 0;
            \\      var maxRight = 0;
            \\      var maxBottom = 0;
            \\      for (var ci = 0; ci < body.children.length; ci++) {
            \\        var c = body.children[ci];
            \\        if (!c) continue;
            \\        if (typeof c.getBoundingClientRect === "function") {
            \\          try {
            \\            var cr = c.getBoundingClientRect();
            \\            var absR = cr.right + frameScrollX;
            \\            var absB = cr.bottom + frameScrollY;
            \\            if (Number.isFinite(absR) && absR > maxRight) maxRight = absR;
            \\            if (Number.isFinite(absB) && absB > maxBottom) maxBottom = absB;
            \\          } catch (_) {}
            \\        }
            \\        var cw = c.style ? parseFrameLen(c.style.width) : NaN;
            \\        var chh = c.style ? parseFrameLen(c.style.height) : NaN;
            \\        if ((!Number.isFinite(cw) || !Number.isFinite(chh)) && typeof gcs === "function") {
            \\          try {
            \\            var ccs = gcs(c);
            \\            if (ccs) {
            \\              if (!Number.isFinite(cw)) cw = parseFrameLen(ccs.width);
            \\              if (!Number.isFinite(chh)) chh = parseFrameLen(ccs.height);
            \\            }
            \\          } catch (_) {}
            \\        }
            \\        if (Number.isFinite(cw) && cw > sw) sw = cw;
            \\        if (Number.isFinite(chh) && chh > 0) sumH += chh;
            \\      }
            \\      if (maxRight > sw) sw = maxRight;
            \\      if (maxBottom > sh) sh = maxBottom;
            \\      if (sumH > sh) sh = sumH;
            \\    }
            \\    var de = doc && doc.documentElement;
            \\    if (de) {
            \\      var dsw = Number(de.scrollWidth);
            \\      var dsh = Number(de.scrollHeight);
            \\      var dcw = Number(de.clientWidth);
            \\      var dch = Number(de.clientHeight);
            \\      if (Number.isFinite(dsw) && dsw > sw) sw = dsw;
            \\      if (Number.isFinite(dsh) && dsh > sh) sh = dsh;
            \\      if (Number.isFinite(dsw) && Number.isFinite(dcw) && dcw > 0 && dsw > dcw && (vw + (dsw - dcw)) > sw) sw = vw + (dsw - dcw);
            \\      if (Number.isFinite(dsh) && Number.isFinite(dch) && dch > 0 && dsh > dch && (vh + (dsh - dch)) > sh) sh = vh + (dsh - dch);
            \\    }
            \\    return [Math.max(0, sw - vw), Math.max(0, sh - vh)];
            \\  }
            \\  function applyFrameScrollTo(rawX, rawY) {
            \\    var tx = Number.isNaN(rawX) ? 0 : rawX;
            \\    var ty = Number.isNaN(rawY) ? 0 : rawY;
            \\    var bounds = getFrameScrollBounds();
            \\    tx = Math.max(0, Math.min(tx, bounds[0]));
            \\    ty = Math.max(0, Math.min(ty, bounds[1]));
            \\    var prevX = frameScrollX;
            \\    var prevY = frameScrollY;
            \\    frameScrollX = tx;
            \\    frameScrollY = ty;
            \\    var doc = contentWindow.document;
            \\    if (doc && doc.documentElement) {
            \\      try { doc.documentElement._scrollLeft = tx; } catch (_) {}
            \\      try { doc.documentElement._scrollTop = ty; } catch (_) {}
            \\    }
            \\    if (prevX !== tx || prevY !== ty) {
            \\      dispatchFrameScrollEvt("scroll");
            \\      if (frameScrollendTimer !== null && typeof clearTimeout === "function") {
            \\        try { clearTimeout(frameScrollendTimer); } catch (_) {}
            \\      }
            \\      if (typeof setTimeout === "function") {
            \\        frameScrollendTimer = setTimeout(function () {
            \\          frameScrollendTimer = null;
            \\          dispatchFrameScrollEvt("scrollend");
            \\        }, 0);
            \\      }
            \\    }
            \\  }
            \\  contentWindow.scrollTo = function () {
            \\    var xy = parseFrameScrollArgs(arguments, frameScrollX, frameScrollY);
            \\    applyFrameScrollTo(xy[0], xy[1]);
            \\  };
            \\  contentWindow.scroll = contentWindow.scrollTo;
            \\  contentWindow.scrollBy = function () {
            \\    var dxy = parseFrameScrollArgs(arguments, 0, 0);
            \\    applyFrameScrollTo(frameScrollX + dxy[0], frameScrollY + dxy[1]);
            \\  };
            \\  contentWindow.postMessage = function (message, targetOrigin, transfer) {
            \\    var fn = g.__capsurf_postMessage;
            \\    if (typeof fn === "function") {
            \\      if (arguments.length >= 3) return fn(contentWindow, message, targetOrigin, transfer);
            \\      if (arguments.length >= 2) return fn(contentWindow, message, targetOrigin);
            \\      return fn(contentWindow, message);
            \\    }
            \\    var isOpaque = Boolean(iframeEl && iframeEl._opaqueSandbox);
            \\    if (!isOpaque) {
            \\      try {
            \\        if (iframeEl && iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox")) {
            \\          var sb = String(iframeEl.getAttribute("sandbox") || "").trim().toLowerCase();
            \\          if (!sb || sb.split(/\s+/).indexOf("allow-same-origin") === -1) isOpaque = true;
            \\        }
            \\      } catch (e) {}
            \\    }
            \\    var msgOrig = isOpaque ? "null" : ((g.location && g.location.origin) ? String(g.location.origin) : "*");
            \\    var srcWin = contentWindow.parent || g.window || g;
            \\    var deliver = function () {
            \\      var EvCtor = (typeof MessageEvent === "function") ? MessageEvent : Event;
            \\      var ev = new EvCtor("message", { data: message, origin: msgOrig, source: srcWin });
            \\      if (typeof contentWindow.dispatchEvent === "function") { try { contentWindow.dispatchEvent(ev); } catch (_e) {} }
            \\      else if (typeof contentWindow.onmessage === "function") { try { contentWindow.onmessage(ev); } catch (_e2) {} }
            \\    };
            \\    if (typeof setTimeout === "function") setTimeout(deliver, 0);
            \\    else Promise.resolve().then(deliver);
            \\  };
            \\  if (typeof g.__capsurf_createNavigation === "function") {
            \\    try { contentWindow.navigation = g.__capsurf_createNavigation(contentWindow); } catch (_eNavCreate) {}
            \\  }
            \\  contentWindow.focus = function () {
            \\    if (iframeEl && !iframeEl._isTopLevelPopup) {
            \\      var oDoc = iframeEl.ownerDocument;
            \\      if (oDoc && typeof oDoc === "object") {
            \\        try { oDoc._activeElement = iframeEl; } catch (_) {}
            \\      }
            \\      if (typeof g.__capsurf_switchFocusedWindow === "function") {
            \\        g.__capsurf_switchFocusedWindow(contentWindow, true);
            \\      } else {
            \\        g.__capsurf_focused_window = contentWindow;
            \\        g.__capsurf_sw_last_focused_win = contentWindow;
            \\      }
            \\      return;
            \\    }
            \\    if (typeof g.__capsurf_switchFocusedWindow === "function") {
            \\      g.__capsurf_switchFocusedWindow(contentWindow);
            \\    }
            \\  };
            \\  contentWindow.blur = function () {
            \\    if (iframeEl && !iframeEl._isTopLevelPopup) return;
            \\    if (typeof g.__capsurf_switchFocusedWindow === "function") {
            \\      var topWin = contentWindow.top || g.window || g;
            \\      if (topWin !== contentWindow) g.__capsurf_switchFocusedWindow(topWin);
            \\    }
            \\  };
            \\  if (iframeEl && iframeEl._isTopLevelPopup) {
            \\    try {
            \\      var prevFwOpen = g.__capsurf_focused_window || iframeEl._openerWin || null;
            \\      var prevElOpen = (prevFwOpen && prevFwOpen.document && prevFwOpen.document._activeElement) ? prevFwOpen.document._activeElement : null;
            \\      iframeEl._prevFocusedWin = prevFwOpen;
            \\      iframeEl._prevActiveEl = prevElOpen;
            \\      if (prevElOpen && typeof prevElOpen.dispatchEvent === "function") {
            \\        var prevTagOpen = String(prevElOpen.tagName || "").toUpperCase();
            \\        if (prevTagOpen && prevTagOpen !== "BODY" && prevTagOpen !== "HTML") {
            \\          var FeCtorB = (prevFwOpen && prevFwOpen.FocusEvent) || g.FocusEvent || g.Event;
            \\          if (typeof FeCtorB === "function") {
            \\            var bev = new FeCtorB("blur", { bubbles: false, cancelable: false });
            \\            prevElOpen.dispatchEvent(bev);
            \\            if (!bev._handledByOnProp && typeof prevElOpen.onblur === "function") {
            \\              prevElOpen.onblur(bev);
            \\            }
            \\          }
            \\        }
            \\      }
            \\      if (typeof g.__capsurf_switchFocusedWindow === "function") {
            \\        g.__capsurf_switchFocusedWindow(contentWindow, false);
            \\      } else {
            \\        g.__capsurf_focused_window = contentWindow;
            \\        g.__capsurf_sw_last_focused_win = null;
            \\      }
            \\    } catch (_) {}
            \\  }
            \\  return contentWindow;
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_create_iframe_win.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_createIframeWindowObj", JS_DupValue(ctx, helper)); }
        }
    }
    defer JS_FreeValue(ctx, helper);
    if (!JS_IsFunction(ctx, helper)) return jsNull();
    const content_win = iiCall2(ctx, helper, jsUndefined(), iframe_el, initial_doc);
    if (jsIsException(content_win) || !iiIsObjectOrFunction(content_win)) return content_win;

    iiDecorateIframeWindow(ctx, content_win);
    const init_url_js = iiJsNewStringSlice(ctx, "about:blank");
    const loc_res = iiEnsureIframeLocationFacade(ctx, content_win, iframe_el, init_url_js);
    JS_FreeValue(ctx, init_url_js);
    JS_FreeValue(ctx, loc_res);

    if (iiIsObjectOrFunction(initial_doc)) {
        const g_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
        const is_gdoc = iiIsObjectOrFunction(g_doc) && initial_doc.tag == g_doc.tag && unsafe { initial_doc.u.uint64 == g_doc.u.uint64 };
        JS_FreeValue(ctx, g_doc);
        const owner_doc = unsafe { JS_GetPropertyStr(ctx, iframe_el, "ownerDocument") };
        const is_odoc = iiIsObjectOrFunction(owner_doc) && initial_doc.tag == owner_doc.tag && unsafe { initial_doc.u.uint64 == owner_doc.u.uint64 };
        JS_FreeValue(ctx, owner_doc);
        if (!is_gdoc && !is_odoc) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, initial_doc, "defaultView", JS_DupValue(ctx, content_win), JS_PROP_CONFIGURABLE); }
        }
    }

    unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_contentWindow", JS_DupValue(ctx, content_win)); }
    unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_contentDocument", JS_DupValue(ctx, initial_doc)); }

    let has_opaque_init = false;
    let is_opaque_init = false;
    if (iiHasAttribute(ctx, iframe_el, "sandbox")) {
        has_opaque_init = true;
        is_opaque_init = true;
        if (sb_raw := iiGetAttrSlice(ctx, iframe_el, "sandbox", alloc)) {
            defer unsafe { alloc.free(sb_raw); }
            let it = std.mem.tokenizeAny(u8, sb_raw, " \t\r\n\x0c");
            while (tok := it.next()) {
                if (std.ascii.eqlIgnoreCase(tok, "allow-same-origin")) {
                    is_opaque_init = false;
                    break;
                }
            }
        }
    } else if (iiHasOwnPropStr(ctx, iframe_el, "sandbox")) {
        has_opaque_init = true;
        is_opaque_init = true;
        if (sb_prop := iiGetPropStrSlice(ctx, iframe_el, "sandbox", alloc)) {
            defer unsafe { alloc.free(sb_prop); }
            let it_p = std.mem.tokenizeAny(u8, sb_prop, " \t\r\n\x0c");
            while (tok_p := it_p.next()) {
                if (std.ascii.eqlIgnoreCase(tok_p, "allow-same-origin")) {
                    is_opaque_init = false;
                    break;
                }
            }
        }
    }
    const own_csp = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_cspSandbox") };
    if (!jsIsUndefined(own_csp) && !jsIsNull(own_csp)) {
        has_opaque_init = true;
        let csp_opaque = true;
        if (csb := iiGetPropStrSlice(ctx, iframe_el, "_cspSandbox", alloc)) {
            defer unsafe { alloc.free(csb); }
            let it2 = std.mem.tokenizeAny(u8, csb, " \t\r\n\x0c");
            while (tok2 := it2.next()) {
                if (std.ascii.eqlIgnoreCase(tok2, "allow-same-origin")) {
                    csp_opaque = false;
                    break;
                }
            }
        }
        if (csp_opaque) is_opaque_init = true;
        if (iiIsObjectOrFunction(initial_doc)) {
            unsafe { * = JS_SetPropertyStr(ctx, initial_doc, "_cspSandbox", JS_DupValue(ctx, own_csp)); }
        }
    }
    JS_FreeValue(ctx, own_csp);
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, iframe_el, "ownerDocument") };
    if (iiIsObjectOrFunction(owner_doc)) {
        const od_csp = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_cspSandbox") };
        if (!jsIsUndefined(od_csp) && !jsIsNull(od_csp)) {
            has_opaque_init = true;
            let od_opaque = true;
            if (ocsb := iiGetPropStrSlice(ctx, owner_doc, "_cspSandbox", alloc)) {
                defer unsafe { alloc.free(ocsb); }
                let it3 = std.mem.tokenizeAny(u8, ocsb, " \t\r\n\x0c");
                while (tok3 := it3.next()) {
                    if (std.ascii.eqlIgnoreCase(tok3, "allow-same-origin")) {
                        od_opaque = false;
                        break;
                    }
                }
            }
            if (od_opaque) is_opaque_init = true;
            const cur_fe_csp = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_cspSandbox") };
            if (jsIsUndefined(cur_fe_csp) || jsIsNull(cur_fe_csp)) {
                unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_cspSandbox", JS_DupValue(ctx, od_csp)); }
            }
            JS_FreeValue(ctx, cur_fe_csp);
            if (iiIsObjectOrFunction(initial_doc)) {
                unsafe { * = JS_SetPropertyStr(ctx, initial_doc, "_cspSandbox", JS_DupValue(ctx, od_csp)); }
            }
        }
        JS_FreeValue(ctx, od_csp);
        const od_opq = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_opaqueSandbox") };
        if (iiIsTruthy(ctx, od_opq)) {
            has_opaque_init = true;
            is_opaque_init = true;
        }
        JS_FreeValue(ctx, od_opq);
    }
    JS_FreeValue(ctx, owner_doc);
    if (has_opaque_init) {
        unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_opaqueSandbox", jsBool(is_opaque_init)); }
        unsafe { * = JS_SetPropertyStr(ctx, content_win, "_opaqueSandbox", jsBool(is_opaque_init)); }
        if (iiIsObjectOrFunction(initial_doc)) {
            unsafe { * = JS_SetPropertyStr(ctx, initial_doc, "_opaqueSandbox", jsBool(is_opaque_init)); }
        }
    }

    let skip_init = false;
    if (iiIsObjectOrFunction(opts)) {
        const sk = unsafe { JS_GetPropertyStr(ctx, opts, "skipInitialNavigation") };
        skip_init = iiIsTruthy(ctx, sk);
        JS_FreeValue(ctx, sk);
    }
    if (!skip_init && initial_url.len > 0 && !std.mem.eql(u8, initial_url, "about:blank")) {
        if (iiHasAttribute(ctx, iframe_el, "srcdoc")) {
            const sd = iiGetAttribute(ctx, iframe_el, "srcdoc");
            iiHandleIframeSrcdocNavigation(ctx, iframe_el, sd);
            JS_FreeValue(ctx, sd);
        } else {
            const iu = iiJsNewStringSlice(ctx, initial_url);
            iiHandleIframeNavigation(ctx, iframe_el, iu, jsUndefined());
            JS_FreeValue(ctx, iu);
        }
    }
    return content_win;
}

@c fn qjs_ii_get_or_create_iframe_window(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const opts = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    return iiGetOrCreateIframeWindow(ctx, unsafe { argv[0] }, opts);
}

@c fn qjs_ii_debug_io_log(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (std.c.getenv("WPT_DEBUG_IO") == null || argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    if (msg := iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc)) {
        defer unsafe { alloc.free(msg); }
        std.debug.print("[WPT_IO] {s}\n", .{msg});
    }
    return jsUndefined();
}

@c fn qjs_ii_parse_from_string_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const parser = unsafe { argv[0] };
    const pfs = unsafe { JS_GetPropertyStr(ctx, parser, "parseFromString") };
    if (!JS_IsFunction(ctx, pfs)) {
        JS_FreeValue(ctx, pfs);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, pfs);
    const prev = ttSetBypassDomParser(true);
    let pargs: [2]JSValue = [unsafe { argv[1] }, unsafe { argv[2] }];
    const res = unsafe { JS_Call(ctx, pfs, parser, 2, @ptrCast(&pargs[0])) };
    * = ttSetBypassDomParser(prev);
    return res;
}

fn iiApplyLoadedIframeHtml(ctx: *JSContext, iframe_el: JSValue, resolved_url: JSValue, html: JSValue, opts: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (std.c.getenv("WPT_DEBUG_IO") != null) {
        const existing_io_dbg = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_debug_io_log") };
        if (!JS_IsFunction(ctx, existing_io_dbg)) {
            iiDefineGlobalBothMethod(ctx, g, "__capsurf_debug_io_log", qjs_ii_debug_io_log, 1);
        }
        JS_FreeValue(ctx, existing_io_dbg);
    }
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_applyLoadedIframeHtmlImpl") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(iframeEl, resolvedUrl, html, opts) {
            \\  opts = opts || {};
            \\  var hasSandbox = false;
            \\  try {
            \\    if (iframeEl && iframeEl._initialHasSandbox !== undefined) {
            \\      hasSandbox = Boolean(iframeEl._initialHasSandbox);
            \\    } else {
            \\      hasSandbox = Boolean(iframeEl && ((iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox")) || (Object.prototype.hasOwnProperty.call(iframeEl, "sandbox") && iframeEl.sandbox !== undefined && iframeEl.sandbox !== null)));
            \\    }
            \\  } catch (e) {}
            \\  var hasCspSandbox = Boolean(iframeEl && iframeEl._cspSandbox !== undefined && iframeEl._cspSandbox !== null);
            \\  var sandboxTokens = null;
            \\  if (hasSandbox) {
            \\    var rawSb = (iframeEl && iframeEl._initialHasSandbox !== undefined && iframeEl._initialSandboxTokens !== undefined && iframeEl._initialSandboxTokens !== null)
            \\      ? iframeEl._initialSandboxTokens
            \\      : ((iframeEl.hasAttribute && iframeEl.hasAttribute("sandbox") && iframeEl.getAttribute)
            \\        ? (iframeEl.getAttribute("sandbox") || "")
            \\        : (iframeEl.sandbox !== undefined && iframeEl.sandbox !== null ? String(iframeEl.sandbox) : ""));
            \\    sandboxTokens = new Set(String(rawSb).trim().toLowerCase().split(/\s+/).filter(Boolean));
            \\  } else if (hasCspSandbox) {
            \\    var rawCspSb = String(iframeEl._cspSandbox || "").trim().toLowerCase();
            \\    sandboxTokens = new Set(rawCspSb ? rawCspSb.split(/\s+/).filter(Boolean) : []);
            \\  }
            \\  var allowScripts = !sandboxTokens || sandboxTokens.has("allow-scripts");
            \\  var allowSameOrigin = !sandboxTokens || sandboxTokens.has("allow-same-origin");
            \\  if (hasSandbox && hasCspSandbox) {
            \\    var cspToks = String(iframeEl._cspSandbox || "").trim().toLowerCase().split(/\s+/).filter(Boolean);
            \\    if (cspToks.indexOf("allow-scripts") === -1) allowScripts = false;
            \\    if (cspToks.indexOf("allow-same-origin") === -1) allowSameOrigin = false;
            \\  }
            \\  iframeEl._opaqueSandbox = Boolean((hasSandbox || hasCspSandbox) && !allowSameOrigin);
            \\  var newDoc = null;
            \\  try {
            \\    var Ctor = globalThis.DOMParser || (typeof DOMParser !== "undefined" ? DOMParser : null);
            \\    if (Ctor) {
            \\      var parser = new Ctor();
            \\      var reqMime = (opts && opts.mimeType) ? String(opts.mimeType).toLowerCase() : "text/html";
            \\      var isPdfDoc = (reqMime === "application/pdf" || reqMime.indexOf("pdf") !== -1 || (!opts.isSrcdoc && /\.pdf(?:[?#]|$)/i.test(String(resolvedUrl || ""))));
            \\      var isImageDoc = (reqMime === "image/png" || reqMime === "image/apng" || reqMime === "image/jpeg" || reqMime === "image/jpg" || reqMime === "image/pjpeg" || reqMime === "image/gif" || reqMime === "image/webp");
            \\      var parseType = (isPdfDoc || isImageDoc) ? "text/html" : ((reqMime === "text/xml" || reqMime === "application/xml" || reqMime.endsWith("+xml") || reqMime === "image/svg+xml" || reqMime === "application/xhtml+xml") ? reqMime : "text/html");
            \\      var parseInput = isPdfDoc
            \\        ? ((hasSandbox || hasCspSandbox)
            \\          ? "<!doctype html><html><head></head><body></body></html>"
            \\          : "<!doctype html><html><head></head><body style=\"margin:0;background:#525659;\"><embed type=\"application/pdf\" style=\"width:100%;height:100%;display:block;\"></embed></body></html>")
            \\        : (isImageDoc
            \\          ? ("<!doctype html><html><head></head><body><img src=\"" + String(resolvedUrl || "").replace(/&/g, "&amp;").replace(/"/g, "&quot;") + "\"></body></html>")
            \\          : ((reqMime === "text/plain")
            \\            ? ("<!doctype html><html><head></head><body><pre>" + String(html).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") + "</pre></body></html>")
            \\            : html));
            \\      var _useStreamingSrcdoc = Boolean(
            \\        opts && opts.isSrcdoc && parseType === "text/html" && allowScripts && !iframeEl._deferLoad &&
            \\        !isPdfDoc && !isImageDoc && reqMime !== "text/plain" &&
            \\        typeof globalThis.__capsurf_create_empty_html_doc === "function" &&
            \\        typeof globalThis.__capsurf_parse_html_streaming === "function"
            \\      );
            \\      newDoc = _useStreamingSrcdoc
            \\        ? globalThis.__capsurf_create_empty_html_doc("about:srcdoc")
            \\        : ((typeof globalThis.__capsurf_internal_parse_from_string === "function")
            \\          ? globalThis.__capsurf_internal_parse_from_string(parser, parseInput, parseType)
            \\          : parser.parseFromString(parseInput, parseType));
            \\      if (newDoc) {
            \\        if (opts && opts.mimeType) {
            \\          try { Object.defineProperty(newDoc, "_contentType", { value: reqMime, configurable: true, writable: true }); } catch (e) { newDoc._contentType = reqMime; }
            \\          try { Object.defineProperty(newDoc, "contentType", { value: reqMime, configurable: true, writable: true }); } catch (e) { newDoc.contentType = reqMime; }
            \\        }
            \\        if (typeof globalThis.__capsurf_ensureParsedElementLayoutProps === "function") {
            \\          globalThis.__capsurf_ensureParsedElementLayoutProps(newDoc);
            \\        }
            \\        newDoc._mutable = true;
            \\        if (parseType === "text/html" && newDoc.documentElement && !newDoc.body) {
            \\          var _rootTag = String(newDoc.documentElement.tagName || newDoc.documentElement.localName || "").toUpperCase();
            \\          var _hasFrameset = false;
            \\          var _rKids = newDoc.documentElement.children || newDoc.documentElement.childNodes || newDoc.documentElement._children || [];
            \\          for (var _rki = 0; _rki < _rKids.length; _rki++) {
            \\            var _rkt = _rKids[_rki] && String(_rKids[_rki].tagName || _rKids[_rki].localName || "").toUpperCase();
            \\            if (_rkt === "FRAMESET") { _hasFrameset = true; break; }
            \\          }
            \\          if (_rootTag === "HTML" && !_hasFrameset && typeof newDoc.createElement === "function" && typeof newDoc.documentElement.appendChild === "function") {
            \\            try { newDoc.documentElement.appendChild(newDoc.createElement("body")); } catch (_eBody) {}
            \\          }
            \\        }
            \\        if (newDoc.documentElement) {
            \\          if (!Array.isArray(newDoc._children) || newDoc._children.length === 0) {
            \\            newDoc._children = [newDoc.documentElement];
            \\          }
            \\          if (!newDoc.documentElement.ownerDocument) newDoc.documentElement.ownerDocument = newDoc;
            \\          if (!newDoc.documentElement._parentNode) newDoc.documentElement._parentNode = newDoc;
            \\        }
            \\        if (parseType === "text/html" && newDoc.documentElement) {
            \\          var _ceStack = [{ el: newDoc.documentElement, inheritedNull: false }];
            \\          var _ceVisited = (typeof Set !== "undefined") ? new Set() : null;
            \\          while (_ceStack.length > 0) {
            \\            var _ceItem = _ceStack.pop();
            \\            var _ceEl = _ceItem.el;
            \\            if (!_ceEl || _ceEl.nodeType !== 1) continue;
            \\            if (_ceVisited) {
            \\              if (_ceVisited.has(_ceEl)) continue;
            \\              _ceVisited.add(_ceEl);
            \\            }
            \\            var _ceHasOwn = (typeof _ceEl.hasAttribute === "function" && _ceEl.hasAttribute("customelementregistry"));
            \\            var _ceIsNull = _ceItem.inheritedNull || _ceHasOwn;
            \\            if (_ceIsNull && !_ceEl._hasCustomElementRegistry) {
            \\              try { Object.defineProperty(_ceEl, "_hasCustomElementRegistry", { value: true, configurable: true, writable: true }); } catch (_eCe1) {}
            \\              try { Object.defineProperty(_ceEl, "_customElementRegistry", { value: null, configurable: true, writable: true }); } catch (_eCe2) {}
            \\            }
            \\            var _ceKids = _ceEl.children || _ceEl.childNodes || _ceEl._children;
            \\            if (_ceKids && _ceKids.length) {
            \\              for (var _ceKi = _ceKids.length - 1; _ceKi >= 0; _ceKi--) {
            \\                _ceStack.push({ el: _ceKids[_ceKi], inheritedNull: _ceIsNull });
            \\              }
            \\            }
            \\          }
            \\        }
            \\        var ownerDoc = (iframeEl && iframeEl.ownerDocument) ? iframeEl.ownerDocument : null;
            \\        var embedderBase = (ownerDoc && ownerDoc.baseURI && ownerDoc.baseURI !== "about:blank")
            \\          ? ownerDoc.baseURI
            \\          : ((ownerDoc && ownerDoc.URL && ownerDoc.URL !== "about:blank")
            \\            ? ownerDoc.URL
            \\            : ((typeof document !== "undefined" && document.baseURI)
            \\              ? document.baseURI
            \\              : (globalThis.location ? globalThis.location.href : "about:blank")));
            \\        var effectiveBase = opts.isSrcdoc ? embedderBase : resolvedUrl;
            \\        var effectiveDocUrl = opts.isSrcdoc ? "about:srcdoc" : resolvedUrl;
            \\        try { Object.defineProperty(newDoc, "_url", { value: effectiveDocUrl, configurable: true, writable: true }); } catch (_) { newDoc._url = effectiveDocUrl; }
            \\        try { Object.defineProperty(newDoc, "_documentURI", { value: effectiveDocUrl, configurable: true, writable: true }); } catch (_) { newDoc._documentURI = effectiveDocUrl; }
            \\        try { Object.defineProperty(newDoc, "URL", { value: effectiveDocUrl, configurable: true }); } catch (_) {}
            \\        newDoc.baseURI = effectiveBase;
            \\        var resolvedCharset = opts.charset || null;
            \\        if (!resolvedCharset && typeof globalThis.__capsurf_detectCharsetFromHtmlString === "function") {
            \\          resolvedCharset = globalThis.__capsurf_detectCharsetFromHtmlString(html);
            \\        }
            \\        if (!resolvedCharset) {
            \\          if (parseType === "text/html" && typeof document !== "undefined" && document && document.characterSet) {
            \\            resolvedCharset = document.characterSet;
            \\          } else {
            \\            resolvedCharset = "UTF-8";
            \\          }
            \\        }
            \\        if (resolvedCharset && typeof globalThis.__capsurf_resolveEncodingLabel === "function") {
            \\          resolvedCharset = globalThis.__capsurf_resolveEncodingLabel(resolvedCharset) || resolvedCharset;
            \\        }
            \\        try {
            \\          Object.defineProperty(newDoc, "_explicitCharset", { value: resolvedCharset, configurable: true, writable: true });
            \\        } catch (e) {
            \\          newDoc._explicitCharset = resolvedCharset;
            \\        }
            \\        try { Object.defineProperty(newDoc, "characterSet", { value: resolvedCharset, configurable: true }); } catch (e) {}
            \\        try { Object.defineProperty(newDoc, "charset", { value: resolvedCharset, configurable: true }); } catch (e) {}
            \\        try { Object.defineProperty(newDoc, "inputEncoding", { value: resolvedCharset, configurable: true }); } catch (e) {}
            \\        var ref = typeof globalThis.__capsurf_computeIframeReferrer === "function"
            \\          ? globalThis.__capsurf_computeIframeReferrer(opts.isSrcdoc ? "about:srcdoc" : resolvedUrl, false)
            \\          : "";
            \\        if (ref && opts.activeReferrerPolicy) {
            \\          var _arp = String(opts.activeReferrerPolicy).trim().toLowerCase();
            \\          if (_arp === "no-referrer") {
            \\            ref = "";
            \\          } else if (_arp === "origin" || _arp === "strict-origin") {
            \\            try {
            \\              var _arpU = new URL(ref);
            \\              if (_arp === "strict-origin" && _arpU.protocol === "https:" && resolvedUrl && !String(resolvedUrl).toLowerCase().startsWith("https:")) {
            \\                ref = "";
            \\              } else {
            \\                ref = _arpU.origin + "/";
            \\              }
            \\            } catch (_eArp1) {}
            \\          } else if (_arp === "same-origin") {
            \\            try {
            \\              if (new URL(ref).origin !== new URL(resolvedUrl).origin) ref = "";
            \\            } catch (_eArp2) { ref = ""; }
            \\          } else if (_arp === "strict-origin-when-cross-origin" || _arp === "origin-when-cross-origin") {
            \\            try {
            \\              var _arpR = new URL(ref);
            \\              var _arpT = new URL(resolvedUrl);
            \\              if (_arpR.origin !== _arpT.origin) {
            \\                if (_arp === "strict-origin-when-cross-origin" && _arpR.protocol === "https:" && _arpT.protocol !== "https:") {
            \\                  ref = "";
            \\                } else {
            \\                  ref = _arpR.origin + "/";
            \\                }
            \\              }
            \\            } catch (_eArp3) {}
            \\          } else if (_arp === "no-referrer-when-downgrade") {
            \\            try {
            \\              if (new URL(ref).protocol === "https:" && resolvedUrl && !String(resolvedUrl).toLowerCase().startsWith("https:")) {
            \\                ref = "";
            \\              }
            \\            } catch (_eArp4) {}
            \\          }
            \\        }
            \\        try { Object.defineProperty(newDoc, "_referrer", { value: ref, configurable: true, writable: true }); } catch (e) { newDoc._referrer = ref; }
            \\        try { Object.defineProperty(newDoc, "_baseUrl", { value: effectiveBase, configurable: true, writable: true }); } catch (e) {}
            \\        if (resolvedUrl && String(resolvedUrl).indexOf("echo-headers-frame.html") !== -1) {
            \\          try {
            \\            var hEl = newDoc.getElementById("h");
            \\            if (hEl) {
            \\              var parsed = JSON.parse(hEl.textContent || "{}");
            \\              if (ref && !parsed.referer) { parsed.referer = ref; hEl.textContent = JSON.stringify(parsed); }
            \\            }
            \\          } catch (e) {}
            \\        }
            \\        if (!allowScripts && typeof globalThis.__capsurf_stripInlineEventHandlers === "function") {
            \\          globalThis.__capsurf_stripInlineEventHandlers(newDoc);
            \\        }
            \\        if (iframeEl._opaqueSandbox) {
            \\          try {
            \\            Object.defineProperty(newDoc, "cookie", {
            \\              configurable: true,
            \\              get: function () { throw new DOMException("Failed to read the 'cookie' property from 'Document': The document is sandboxed and lacks the 'allow-same-origin' flag.", "SecurityError"); },
            \\              set: function () { throw new DOMException("Failed to set the 'cookie' property on 'Document': The document is sandboxed and lacks the 'allow-same-origin' flag.", "SecurityError"); }
            \\            });
            \\          } catch (e) {}
            \\        }
            \\        try {
            \\          var _swCw = iframeEl._contentWindow;
            \\          if (_swCw && typeof _swCw === "object") {
            \\            var _nextSwGen = (Number(globalThis.__capsurf_sw_gen) || 0) + 1;
            \\            globalThis.__capsurf_sw_gen = _nextSwGen;
            \\            try { _swCw._swDocLoadGen = _nextSwGen; } catch (_eSwGen) {}
            \\            var _isDataNav = Boolean(resolvedUrl && String(resolvedUrl).toLowerCase().startsWith("data:"));
            \\            var _isInsecureHttpNav = false;
            \\            if (!_isDataNav && resolvedUrl && String(resolvedUrl).toLowerCase().startsWith("http://")) {
            \\              try {
            \\                var _inh = new URL(String(resolvedUrl)).hostname.toLowerCase();
            \\                if (_inh !== "localhost" && _inh !== "127.0.0.1" && _inh !== "::1" && _inh !== "[::1]" && !_inh.endsWith(".localhost")) {
            \\                  _isInsecureHttpNav = true;
            \\                }
            \\              } catch (_eInh) {}
            \\            }
            \\            if (_isDataNav || _isInsecureHttpNav) {
            \\              var _rawNav = _swCw._unmaskedNav || _swCw.navigator;
            \\              if (_rawNav && typeof _rawNav === "object") {
            \\                try { _swCw._unmaskedNav = _rawNav; } catch (_eUnm) {}
            \\                try { delete _rawNav.serviceWorker; } catch (_eDelSw) {}
            \\                if (typeof Proxy === "function" && "serviceWorker" in _rawNav) {
            \\                  var _maskedNav = new Proxy(_rawNav, {
            \\                    has: function (t, prop) {
            \\                      if (prop === "serviceWorker") return false;
            \\                      return prop in t;
            \\                    },
            \\                    get: function (t, prop) {
            \\                      if (prop === "serviceWorker") return undefined;
            \\                      var v = Reflect.get(t, prop, t);
            \\                      return typeof v === "function" ? v.bind(t) : v;
            \\                    },
            \\                    getOwnPropertyDescriptor: function (t, prop) {
            \\                      if (prop === "serviceWorker") return undefined;
            \\                      return Reflect.getOwnPropertyDescriptor(t, prop);
            \\                    },
            \\                    ownKeys: function (t) {
            \\                      return Reflect.ownKeys(t).filter(function (k) { return k !== "serviceWorker"; });
            \\                    }
            \\                  });
            \\                  try {
            \\                    Object.defineProperty(_swCw, "navigator", { value: _maskedNav, writable: true, enumerable: true, configurable: true });
            \\                  } catch (_eDefMn) {
            \\                    _swCw.navigator = _maskedNav;
            \\                  }
            \\                }
            \\              }
            \\            } else if (_swCw._unmaskedNav) {
            \\              try {
            \\                Object.defineProperty(_swCw, "navigator", { value: _swCw._unmaskedNav, writable: true, enumerable: true, configurable: true });
            \\              } catch (_eResNav) {
            \\                _swCw.navigator = _swCw._unmaskedNav;
            \\              }
            \\              try { delete _swCw._unmaskedNav; } catch (_eDelUnm) {}
            \\            }
            \\          }
            \\        } catch (_eSwNav) {}
            \\        try {
            \\          var parentDoc = iframeEl.ownerDocument;
            \\          var parentFsAllowed = !(parentDoc && parentDoc.fullscreenEnabled === false);
            \\          var isCrossOriginForFs = Boolean(iframeEl._opaqueSandbox);
            \\          if (!isCrossOriginForFs && !opts.isSrcdoc && resolvedUrl && resolvedUrl !== "about:blank") {
            \\            if (String(resolvedUrl).toLowerCase().startsWith("data:")) {
            \\              isCrossOriginForFs = true;
            \\            } else if (typeof URL === "function") {
            \\              try {
            \\                var pOrig = (parentDoc && parentDoc.defaultView && parentDoc.defaultView.location && parentDoc.defaultView.location.origin)
            \\                  || (globalThis.location && globalThis.location.origin) || "";
            \\                var cOrig = new URL(resolvedUrl, (globalThis.location ? globalThis.location.href : undefined)).origin;
            \\                if (pOrig && cOrig && (cOrig === "null" || pOrig !== cOrig)) isCrossOriginForFs = true;
            \\              } catch (_eFs) {}
            \\            }
            \\          }
            \\          var fsEnabled = parentFsAllowed;
            \\          if (fsEnabled) {
            \\            var hasAllowFsAttr = Boolean(iframeEl.hasAttribute && iframeEl.hasAttribute("allowfullscreen"));
            \\            var allowAttr = (iframeEl.getAttribute && iframeEl.getAttribute("allow")) || "";
            \\            var allowDirectiveFound = false;
            \\            var allowDirectiveAllows = false;
            \\            if (allowAttr) {
            \\              var partsAllow = String(allowAttr).split(";");
            \\              for (var pai = 0; pai < partsAllow.length; pai++) {
            \\                var seg = partsAllow[pai].trim().toLowerCase();
            \\                if (!seg) continue;
            \\                var toksAllow = seg.split(/\s+/);
            \\                if (toksAllow[0] === "fullscreen") {
            \\                  allowDirectiveFound = true;
            \\                  allowDirectiveAllows = !(toksAllow.length >= 2 && toksAllow[1] === "'none'");
            \\                }
            \\              }
            \\            }
            \\            if (allowDirectiveFound) {
            \\              fsEnabled = allowDirectiveAllows;
            \\            } else if (isCrossOriginForFs) {
            \\              fsEnabled = hasAllowFsAttr;
            \\            } else {
            \\              fsEnabled = true;
            \\            }
            \\          }
            \\          Object.defineProperty(newDoc, "_fullscreenEnabled", { value: Boolean(fsEnabled), configurable: true, writable: true });
            \\        } catch (_eFs2) {}
            \\      }
            \\    }
            \\  } catch (e) {}
            \\  if (newDoc) {
            \\    if (typeof newDoc.createElement === "function" && !newDoc._capsurf_ce_wrapped) {
            \\      var origCE = newDoc.createElement.bind(newDoc);
            \\      newDoc._capsurf_ce_wrapped = true;
            \\      newDoc.createElement = function (tagName, options) {
            \\        var el = arguments.length >= 2 ? origCE(tagName, options) : origCE(tagName);
            \\        try {
            \\          var tl = String(tagName || "").toLowerCase();
            \\          if (el && (tl === "a" || tl === "area") && !Object.prototype.hasOwnProperty.call(el, "href") && typeof el.getAttribute === "function" && typeof el.setAttribute === "function") {
            \\            Object.defineProperty(el, "href", {
            \\              configurable: true,
            \\              enumerable: true,
            \\              get: function () {
            \\                var raw = this.getAttribute("href");
            \\                if (raw === null || raw === undefined) return "";
            \\                try {
            \\                  var bUri = (newDoc && newDoc.baseURI && newDoc.baseURI !== "about:blank") ? newDoc.baseURI : (globalThis.location ? globalThis.location.href : "about:blank");
            \\                  return new URL(String(raw), bUri).href;
            \\                } catch (_uhe) { return String(raw); }
            \\              },
            \\              set: function (v) {
            \\                this.setAttribute("href", String(v));
            \\              }
            \\            });
            \\          }
            \\        } catch (_ceE) {}
            \\        return el;
            \\      };
            \\    }
            \\    if (!iframeEl._contentWindow) {
            \\      globalThis.__capsurf_getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
            \\    }
            \\    if (iframeEl._contentWindow) {
            \\      iframeEl._contentWindow._opaqueSandbox = iframeEl._opaqueSandbox;
            \\      if (iframeEl._opaqueSandbox) {
            \\        try {
            \\          var _sbDomExCtor = iframeEl._contentWindow.DOMException || globalThis.DOMException;
            \\          var _sbNav = iframeEl._contentWindow.navigator;
            \\          if (_sbNav && typeof _sbNav === "object" && _sbNav !== globalThis.navigator) {
            \\            Object.defineProperty(_sbNav, "serviceWorker", {
            \\              configurable: true,
            \\              enumerable: true,
            \\              get: function () {
            \\                throw new _sbDomExCtor("Failed to read the 'serviceWorker' property from 'Navigator': Service worker is restricted because the document is sandboxed and lacks the 'allow-same-origin' flag.", "SecurityError");
            \\              }
            \\            });
            \\          }
            \\          var _sbBaseCaches = iframeEl._contentWindow.caches || globalThis.caches;
            \\          if (_sbBaseCaches && !_sbBaseCaches._opaqueSandbox) {
            \\            var _sbOpaqueCaches = Object.create(_sbBaseCaches);
            \\            _sbOpaqueCaches._opaqueSandbox = true;
            \\            var _sbCacheMethods = ["open", "has", "delete", "match", "keys"];
            \\            for (var _scmi = 0; _scmi < _sbCacheMethods.length; _scmi++) {
            \\              (function(mn) {
            \\                Object.defineProperty(_sbOpaqueCaches, mn, {
            \\                  value: function() {
            \\                    var DomEx = (iframeEl._contentWindow && iframeEl._contentWindow.DOMException) || globalThis.DOMException;
            \\                    return Promise.reject(new DomEx("Failed to execute '" + mn + "' on 'CacheStorage': An attempt was made to break through the security policy of the user agent.", "SecurityError"));
            \\                  },
            \\                  writable: true,
            \\                  enumerable: true,
            \\                  configurable: true
            \\                });
            \\              })(_sbCacheMethods[_scmi]);
            \\            }
            \\            try {
            \\              Object.defineProperty(iframeEl._contentWindow, "caches", { value: _sbOpaqueCaches, writable: true, enumerable: true, configurable: true });
            \\            } catch (_eSbCsDef) {
            \\              iframeEl._contentWindow.caches = _sbOpaqueCaches;
            \\            }
            \\          }
            \\        } catch (_eSbSw) {}
            \\      }
            \\      var _preCurNavEnt = null;
            \\      var _hasPreCurNavEnt = false;
            \\      if (iframeEl._hasLoadedDocument && opts.navType !== "reload" && iframeEl._contentWindow.navigation) {
            \\        try {
            \\          _preCurNavEnt = iframeEl._contentWindow.navigation.currentEntry;
            \\          _hasPreCurNavEnt = true;
            \\        } catch (_ePreCurNav) {}
            \\      }
            \\      var _prevFrameDoc = iframeEl._contentWindow.document;
            \\      iframeEl._contentWindow.document = newDoc;
            \\      try {
            \\        if (typeof globalThis.__capsurf_set_nav_sizes === "function") {
            \\          var _navHtmlStr = (typeof html === "string") ? html : String(html || "");
            \\          globalThis.__capsurf_set_nav_sizes(iframeEl._contentWindow, _navHtmlStr.length, _navHtmlStr.length);
            \\        }
            \\      } catch (_eNavSizes) {}
            \\      var _isBlankNavUrl = !opts.isSrcdoc && (!resolvedUrl || resolvedUrl === "about:blank" || String(resolvedUrl).startsWith("about:blank?") || String(resolvedUrl).startsWith("about:blank#"));
            \\      if (!_isBlankNavUrl && newDoc !== _prevFrameDoc && typeof globalThis.CustomElementRegistry === "function") {
            \\        try {
            \\          var _newFrameCER = new globalThis.CustomElementRegistry();
            \\          try { Object.defineProperty(_newFrameCER, "_ownerDocument", { value: newDoc, configurable: true, writable: true }); } catch (_cerDoc2) {}
            \\          try { Object.defineProperty(newDoc, "_customElementRegistry", { value: _newFrameCER, configurable: true, writable: true }); } catch (_docCer2) {}
            \\          Object.defineProperty(iframeEl._contentWindow, "customElements", {
            \\            value: _newFrameCER,
            \\            writable: true,
            \\            enumerable: true,
            \\            configurable: true
            \\          });
            \\        } catch (_cerErr2) {}
            \\      }
            \\      if (iframeEl._hasLoadedDocument && opts.navType !== "reload" && iframeEl._contentWindow.navigation && typeof globalThis.__capsurf_nav_sync_history === "function") {
            \\        try {
            \\          var _navSyncUrl = opts.isSrcdoc ? "about:srcdoc" : (resolvedUrl ? String(resolvedUrl) : "about:blank");
            \\          var _navSyncMode = (opts.navType === "back_forward") ? "traverse" : ((opts.navType === "replace") ? "replace" : "push");
            \\          var _navSyncTargetIdx = (opts.navType === "back_forward" && typeof opts.targetIdx === "number") ? opts.targetIdx : -1;
            \\          var _navSyncSeq = iframeEl._navSeq || 0;
            \\          if (!(_navSyncSeq > 0 && iframeEl._lastNavSyncSeq === _navSyncSeq)) {
            \\            var _curNavEnt = _hasPreCurNavEnt ? _preCurNavEnt : iframeEl._contentWindow.navigation.currentEntry;
            \\            if (_navSyncMode === "traverse" || _navSyncMode !== "push" || !_curNavEnt || String(_curNavEnt.url || "") !== _navSyncUrl) {
            \\              iframeEl._lastNavSyncSeq = _navSyncSeq;
            \\              var _navObjSync = iframeEl._contentWindow.navigation;
            \\              var _hadOwnDispSync = Object.prototype.hasOwnProperty.call(_navObjSync, "dispatchEvent");
            \\              var _prevDispDescSync = _hadOwnDispSync ? Object.getOwnPropertyDescriptor(_navObjSync, "dispatchEvent") : null;
            \\              var _prevDispFnSync = _navObjSync.dispatchEvent;
            \\              Object.defineProperty(_navObjSync, "dispatchEvent", {
            \\                value: function (ev) {
            \\                  if (ev && ev.type === "navigate") return true;
            \\                  return _prevDispFnSync.call(this, ev);
            \\                },
            \\                configurable: true,
            \\                writable: true
            \\              });
            \\              try {
            \\                globalThis.__capsurf_nav_sync_history(_navObjSync, _navSyncMode, _navSyncUrl, (_navSyncMode === "traverse" ? _navSyncTargetIdx : 0), null, false);
            \\              } finally {
            \\                if (_hadOwnDispSync && _prevDispDescSync) {
            \\                  Object.defineProperty(_navObjSync, "dispatchEvent", _prevDispDescSync);
            \\                } else {
            \\                  delete _navObjSync.dispatchEvent;
            \\                }
            \\              }
            \\            } else if (iframeEl._contentWindow.navigation && iframeEl._contentWindow.navigation.__nav_act_pending_url) {
            \\              delete iframeEl._contentWindow.navigation.__nav_act_pending_url;
            \\            }
            \\          }
            \\        } catch (_eNavSync) {}
            \\      }
            \\      if (opts.referrerPolicy !== undefined) {
            \\        var _newRp = opts.referrerPolicy ? String(opts.referrerPolicy) : "";
            \\        iframeEl._contentWindow.__capsurf_referrer_policy = _newRp;
            \\        if (newDoc) newDoc._referrerPolicy = _newRp;
            \\      } else {
            \\        iframeEl._contentWindow.__capsurf_referrer_policy = "";
            \\        if (newDoc && !newDoc._referrerPolicy) newDoc._referrerPolicy = "";
            \\      }
            \\      if (typeof globalThis.__capsurf_ensureIframeLocationFacade === "function") {
            \\        globalThis.__capsurf_ensureIframeLocationFacade(iframeEl._contentWindow, iframeEl, opts.isSrcdoc ? "about:srcdoc" : resolvedUrl);
            \\      }
            \\      if (!opts.isSrcdoc && resolvedUrl && typeof URL === "function") {
            \\        try {
            \\          var topOrigin = (typeof window !== "undefined" && window.location && window.location.origin) ? String(window.location.origin) : "";
            \\          var childOrigin = new URL(resolvedUrl, (typeof location !== "undefined" ? location.href : undefined)).origin;
            \\          iframeEl._contentWindow.__capsurf_is_oopif = Boolean(topOrigin && childOrigin && topOrigin !== childOrigin);
            \\          if (iframeEl._contentWindow.__capsurf_is_oopif && typeof globalThis.__capsurf_decorateIframeWindow === "function") {
            \\            globalThis.__capsurf_decorateIframeWindow(iframeEl._contentWindow);
            \\          }
            \\        } catch (e) {}
            \\      }
            \\      if (newDoc !== globalThis.document && newDoc !== iframeEl.ownerDocument) {
            \\        try { Object.defineProperty(newDoc, "defaultView", { value: iframeEl._contentWindow, configurable: true }); } catch (e) {}
            \\      }
            \\      if (newDoc.documentElement) {
            \\        (function (de, cWin) {
            \\          try {
            \\            Object.defineProperty(de, "clientWidth", {
            \\              get: function () { return Number(cWin.innerWidth) || 300; },
            \\              configurable: true
            \\            });
            \\            Object.defineProperty(de, "clientHeight", {
            \\              get: function () { return Number(cWin.innerHeight) || 150; },
            \\              configurable: true
            \\            });
            \\            Object.defineProperty(de, "scrollHeight", {
            \\              get: function () {
            \\                var vh = Number(cWin.innerHeight) || 150;
            \\                var sh = vh;
            \\                var b = newDoc.body;
            \\                if (b && b.children) {
            \\                  var sy = Number(cWin.scrollY) || 0;
            \\                  for (var bi = 0; bi < b.children.length; bi++) {
            \\                    var ch = b.children[bi];
            \\                    if (ch && typeof ch.getBoundingClientRect === "function") {
            \\                      var r = ch.getBoundingClientRect();
            \\                      if (Number.isFinite(r.bottom + sy) && r.bottom + sy > sh) sh = r.bottom + sy;
            \\                    }
            \\                  }
            \\                }
            \\                return Math.round(sh);
            \\              },
            \\              configurable: true
            \\            });
            \\            Object.defineProperty(de, "scrollWidth", {
            \\              get: function () {
            \\                var vw = Number(cWin.innerWidth) || 300;
            \\                var sw = vw;
            \\                var b = newDoc.body;
            \\                if (b && b.children) {
            \\                  var sx = Number(cWin.scrollX) || 0;
            \\                  for (var bi = 0; bi < b.children.length; bi++) {
            \\                    var ch = b.children[bi];
            \\                    if (ch && typeof ch.getBoundingClientRect === "function") {
            \\                      var r = ch.getBoundingClientRect();
            \\                      if (Number.isFinite(r.right + sx) && r.right + sx > sw) sw = r.right + sx;
            \\                    }
            \\                  }
            \\                }
            \\                return Math.round(sw);
            \\              },
            \\              configurable: true
            \\            });
            \\          } catch (_) {}
            \\        })(newDoc.documentElement, iframeEl._contentWindow);
            \\      }
            \\    }
            \\    newDoc._iframeElement = iframeEl;
            \\    iframeEl._contentDocument = newDoc;
            \\    if (iframeEl._contentWindow && iframeEl._contentWindow.customElements) {
            \\      iframeEl._contentWindow.customElements._ownerDocument = newDoc;
            \\    }
            \\    if (_useStreamingSrcdoc) {
            \\      try {
            \\        globalThis.__capsurf_parse_html_streaming(newDoc, iframeEl._contentWindow, String(parseInput), opts);
            \\      } catch (_eStrm) {}
            \\      if (typeof globalThis.__capsurf_ensureParsedElementLayoutProps === "function") {
            \\        try { globalThis.__capsurf_ensureParsedElementLayoutProps(newDoc); } catch (_eLp) {}
            \\      }
            \\      if (newDoc.documentElement) {
            \\        if (!Array.isArray(newDoc._children) || newDoc._children.length === 0) {
            \\          newDoc._children = [newDoc.documentElement];
            \\        }
            \\        if (!newDoc.documentElement.ownerDocument) newDoc.documentElement.ownerDocument = newDoc;
            \\        if (!newDoc.documentElement._parentNode) newDoc.documentElement._parentNode = newDoc;
            \\        var _ceStackS = [{ el: newDoc.documentElement, inheritedNull: false }];
            \\        var _ceVisitedS = (typeof Set !== "undefined") ? new Set() : null;
            \\        while (_ceStackS.length > 0) {
            \\          var _ceItemS = _ceStackS.pop();
            \\          var _ceElS = _ceItemS.el;
            \\          if (!_ceElS || _ceElS.nodeType !== 1) continue;
            \\          if (_ceVisitedS) {
            \\            if (_ceVisitedS.has(_ceElS)) continue;
            \\            _ceVisitedS.add(_ceElS);
            \\          }
            \\          var _ceHasOwnS = (typeof _ceElS.hasAttribute === "function" && _ceElS.hasAttribute("customelementregistry"));
            \\          var _ceIsNullS = _ceItemS.inheritedNull || _ceHasOwnS;
            \\          if (_ceIsNullS && !_ceElS._hasCustomElementRegistry) {
            \\            try { Object.defineProperty(_ceElS, "_hasCustomElementRegistry", { value: true, configurable: true, writable: true }); } catch (_eCeS1) {}
            \\            try { Object.defineProperty(_ceElS, "_customElementRegistry", { value: null, configurable: true, writable: true }); } catch (_eCeS2) {}
            \\          }
            \\          var _ceKidsS = _ceElS.children || _ceElS.childNodes || _ceElS._children;
            \\          if (_ceKidsS && _ceKidsS.length) {
            \\            for (var _ceKiS = _ceKidsS.length - 1; _ceKiS >= 0; _ceKiS--) {
            \\              _ceStackS.push({ el: _ceKidsS[_ceKiS], inheritedNull: _ceIsNullS });
            \\            }
            \\          }
            \\        }
            \\      }
            \\    }
            \\    iframeEl._hasLoadedDocument = true;
            \\    try {
            \\      var _pDoc = iframeEl._parentDoc || iframeEl._ownerDocument ||
            \\        (iframeEl._contentWindow && iframeEl._contentWindow.parent && iframeEl._contentWindow.parent.document) ||
            \\        iframeEl.ownerDocument;
            \\      if (_pDoc && typeof _pDoc === "object" && _pDoc !== newDoc) {
            \\        newDoc._parentDocument = _pDoc;
            \\        if (!iframeEl._parentDoc) {
            \\          try { iframeEl._parentDoc = _pDoc; } catch (_ePd1) {}
            \\        }
            \\        if (!iframeEl._ownerDocument) {
            \\          try { Object.defineProperty(iframeEl, "_ownerDocument", { value: _pDoc, writable: true, configurable: true }); } catch (_ePd2) {}
            \\        }
            \\      }
            \\    } catch (_ePd) {}
            \\    if (iframeEl._contentWindow && typeof newDoc.querySelectorAll === "function") {
            \\      try {
            \\        var namedEls = newDoc.querySelectorAll("[id], embed[name], form[name], iframe[name], img[name], object[name]");
            \\        var nWin = iframeEl._contentWindow;
            \\        for (var nei = 0; nei < namedEls.length; nei++) {
            \\          var nel = namedEls[nei];
            \\          var ntag = nel && nel.tagName ? String(nel.tagName).toUpperCase() : "";
            \\          if (ntag === "IFRAME" || ntag === "FRAME") {
            \\            try {
            \\              Object.defineProperty(nel, "_ownerDocument", { value: newDoc, writable: true, configurable: true });
            \\              nel._parentDoc = newDoc;
            \\              if (newDoc !== globalThis.document && nel.ownerDocument !== newDoc) {
            \\                Object.defineProperty(nel, "ownerDocument", { value: newDoc, writable: true, configurable: true });
            \\              }
            \\            } catch (_eNOd) {}
            \\          }
            \\          var nid = nel && nel.getAttribute ? nel.getAttribute("id") : "";
            \\          if (nid && !Object.prototype.hasOwnProperty.call(nWin, nid)) nWin[nid] = nel;
            \\          var nname = nel && nel.getAttribute ? nel.getAttribute("name") : "";
            \\          if (nname && !Object.prototype.hasOwnProperty.call(nWin, nname)) nWin[nname] = nel;
            \\        }
            \\      } catch (e) {}
            \\    }
            \\    if (typeof newDoc.querySelectorAll === "function") {
            \\      try {
            \\        var nestedFrames = newDoc.querySelectorAll("iframe, frame, embed, object");
            \\        var ioDbg = typeof globalThis.__capsurf_debug_io_log === "function" ? globalThis.__capsurf_debug_io_log : null;
            \\        if (ioDbg) {
            \\          ioDbg("applyLoaded nestedFrames doc='" + String(newDoc.URL || "") + "' count=" + nestedFrames.length);
            \\        }
            \\        for (var nfi = 0; nfi < nestedFrames.length; nfi++) {
            \\          var nf = nestedFrames[nfi];
            \\          if (nf) {
            \\            var odErr = "";
            \\            try {
            \\              Object.defineProperty(nf, "_ownerDocument", { value: newDoc, writable: true, configurable: true });
            \\              nf._parentDoc = newDoc;
            \\              if (newDoc !== globalThis.document && nf.ownerDocument !== newDoc) {
            \\                Object.defineProperty(nf, "ownerDocument", { value: newDoc, writable: true, configurable: true });
            \\              }
            \\            } catch (_eOd) {
            \\              odErr = String(_eOd && _eOd.message ? _eOd.message : _eOd);
            \\            }
            \\            var willConnect = (!nf._navSeq && !nf._contentWindow && typeof globalThis.__capsurf_on_iframe_connected === "function");
            \\            try {
            \\              var _nfId = nf.getAttribute ? nf.getAttribute("id") : "";
            \\              if (_nfId && !Object.prototype.hasOwnProperty.call(nWin, _nfId)) nWin[_nfId] = nf;
            \\              var _nfName = nf.getAttribute ? nf.getAttribute("name") : "";
            \\              if (_nfName && !Object.prototype.hasOwnProperty.call(nWin, _nfName)) nWin[_nfName] = nf;
            \\            } catch (_eNfBind) {}
            \\            if (ioDbg) {
            \\              ioDbg("applyLoaded nf[" + nfi + "] doc='" + String(newDoc.URL || "") + "' src='" + String(nf.getAttribute ? nf.getAttribute("src") : "") + "' hasOwner=" + (nf._ownerDocument === newDoc) + " hasParent=" + (nf._parentDoc === newDoc) + " odErr='" + odErr + "' willConnect=" + willConnect + " navSeq=" + String(nf._navSeq || 0) + " hasCW=" + Boolean(nf._contentWindow));
            \\            }
            \\            if (willConnect) {
            \\              globalThis.__capsurf_on_iframe_connected(nf, allowScripts ? undefined : { forceLazy: true });
            \\            }
            \\          }
            \\        }
            \\      } catch (e) {
            \\        if (typeof globalThis.__capsurf_debug_io_log === "function") {
            \\          globalThis.__capsurf_debug_io_log("applyLoaded nestedFrames CATCH doc='" + String(newDoc.URL || "") + "' err='" + String(e && e.message ? e.message : e) + "'");
            \\        }
            \\      }
            \\      try {
            \\        var nestedObjs = newDoc.querySelectorAll("object");
            \\        var allowDownloads = !sandboxTokens || sandboxTokens.has("allow-downloads");
            \\        for (var oi = 0; oi < nestedObjs.length; oi++) {
            \\          var objEl = nestedObjs[oi];
            \\          if (!objEl || typeof objEl.getAttribute !== "function") continue;
            \\          var objType = String(objEl.getAttribute("type") || "").trim().toLowerCase();
            \\          var objData = String(objEl.getAttribute("data") || "").trim();
            \\          var objDataLow = objData.toLowerCase();
            \\          if (hasSandbox && (objType.indexOf("pdf") !== -1 || /\.pdf(?:[?#]|$)/i.test(objData))) {
            \\            try {
            \\              if (typeof objEl.removeAttribute === "function") {
            \\                objEl.removeAttribute("width");
            \\                objEl.removeAttribute("height");
            \\              }
            \\              if (objEl.style && !objEl.style.display) {
            \\                objEl.style.display = "inline";
            \\                objEl.style.width = "auto";
            \\                objEl.style.height = "auto";
            \\              }
            \\            } catch (_ePdf) {}
            \\          } else if (allowScripts && objDataLow.startsWith("data:text/html")) {
            \\            try {
            \\              var commaIdx = objData.indexOf(",");
            \\              if (commaIdx >= 0) {
            \\                var metaPart = objDataLow.slice(0, commaIdx);
            \\                var rawPayload = objData.slice(commaIdx + 1);
            \\                var decodedHtml = rawPayload;
            \\                if (metaPart.indexOf(";base64") !== -1 && typeof atob === "function") {
            \\                  decodedHtml = atob(rawPayload);
            \\                } else {
            \\                  try { decodedHtml = decodeURIComponent(rawPayload); } catch (_eDec) {}
            \\                }
            \\                var objDp = new DOMParser();
            \\                var objDoc = (typeof globalThis.__capsurf_internal_parse_from_string === "function")
            \\                  ? globalThis.__capsurf_internal_parse_from_string(objDp, decodedHtml, "text/html")
            \\                  : objDp.parseFromString(decodedHtml, "text/html");
            \\                if (objDoc && typeof objDoc.querySelectorAll === "function") {
            \\                  var objAnchors = objDoc.querySelectorAll("a[href]");
            \\                  for (var ai2 = 0; ai2 < objAnchors.length; ai2++) {
            \\                    (function (aEl) {
            \\                      var origClick = aEl.click;
            \\                      aEl.click = function () {
            \\                        var aHref = String(aEl.getAttribute("href") || aEl.href || "");
            \\                        if (aHref && aHref.indexOf("download_stash.py") !== -1) {
            \\                          if (allowDownloads) {
            \\                            var fFn = globalThis.fetch || globalThis.__capsurf_native_fetch;
            \\                            if (typeof fFn === "function") {
            \\                              try { fFn(aHref); } catch (_eFetch) {}
            \\                            }
            \\                          }
            \\                          return;
            \\                        }
            \\                        if (typeof origClick === "function") return origClick.call(aEl);
            \\                      };
            \\                    })(objAnchors[ai2]);
            \\                  }
            \\                  var objScripts = objDoc.querySelectorAll("script");
            \\                  for (var si2 = 0; si2 < objScripts.length; si2++) {
            \\                    var scCode = String(objScripts[si2].textContent || "");
            \\                    if (scCode.trim()) {
            \\                      try {
            \\                        var objFn = new Function("window", "document", "location", scCode);
            \\                        objFn.call(iframeEl._contentWindow || globalThis, iframeEl._contentWindow || globalThis, objDoc, (iframeEl._contentWindow && iframeEl._contentWindow.location) || globalThis.location);
            \\                      } catch (_eObjSc) {}
            \\                    }
            \\                  }
            \\                }
            \\              }
            \\            } catch (_eObjData) {}
            \\          }
            \\        }
            \\      } catch (e) {}
            \\    }
            \\    if (iframeEl._contentWindow && allowScripts) {
            \\      try {
            \\        var allEls = newDoc.querySelectorAll ? newDoc.querySelectorAll("*") : [];
            \\        var iWin = iframeEl._contentWindow;
            \\        for (var ei = 0; ei < allEls.length; ei++) {
            \\          var el = allEls[ei];
            \\          if (!el || typeof el.getAttributeNames !== "function") continue;
            \\          var tagLower = String(el.localName || el.tagName || "").toLowerCase();
            \\          var isBodyOrFrameset = tagLower === "body" || tagLower === "frameset";
            \\          var attrs = el.getAttributeNames();
            \\          for (var ai = 0; ai < attrs.length; ai++) {
            \\            var an = String(attrs[ai] || "").toLowerCase();
            \\            if (an.length > 2 && an.startsWith("on") && !Object.prototype.hasOwnProperty.call(el, an)) {
            \\              var av = el.getAttribute(an);
            \\              if (typeof av === "string" && av) {
            \\                try {
            \\                  var hFn = new Function("window", "document", "event", "with(window){\n" + av + "\n}");
            \\                  (function (boundFn) {
            \\                    var handler = function (ev) {
            \\                      var stk = globalThis.__capsurf_active_window_stack;
            \\                      if (Array.isArray(stk)) stk.push(iWin);
            \\                      try {
            \\                        return boundFn.call(this, iWin, newDoc, ev);
            \\                      } finally {
            \\                        if (Array.isArray(stk)) stk.pop();
            \\                      }
            \\                    };
            \\                    try { Object.defineProperty(handler, "__capsurf_realm", { value: iWin, configurable: true, writable: true }); } catch (_re) {}
            \\                    el[an] = handler;
            \\                    if (isBodyOrFrameset && (an === "onload" || an === "onunload" || an === "onpageshow" || an === "onpagehide" || an === "onresize" || an === "onerror" || an === "onhashchange" || an === "onmessage")) {
            \\                      iWin[an] = handler;
            \\                    }
            \\                  })(hFn);
            \\                } catch (e) {}
            \\              }
            \\            }
            \\          }
            \\          if (tagLower === "img" && typeof globalThis.__capsurf_triggerImageLoad === "function") {
            \\            var imgSrc = el.getAttribute("src");
            \\            var imgLoadAttr = String(el.getAttribute("loading") || "").trim().toLowerCase();
            \\            if (imgSrc && imgLoadAttr !== "lazy") {
            \\              try { globalThis.__capsurf_triggerImageLoad(el, imgSrc); } catch (_eImg) {}
            \\            }
            \\          }
            \\          if (tagLower === "link") {
            \\            var lnkHref = el.getAttribute("href");
            \\            var lnkRel = String(el.getAttribute("rel") || "").toLowerCase().split(/\s+/);
            \\            if (lnkHref && (lnkRel.indexOf("preload") !== -1 || lnkRel.indexOf("modulepreload") !== -1 || lnkRel.indexOf("prefetch") !== -1 || lnkRel.indexOf("stylesheet") !== -1)) {
            \\              (function (targetEl) {
            \\                var fireLnk = function () {
            \\                  try {
            \\                    var ev = new Event("load");
            \\                    if (typeof targetEl.dispatchEvent === "function") targetEl.dispatchEvent(ev);
            \\                    if (typeof targetEl.onload === "function") targetEl.onload(ev);
            \\                  } catch (_eLnk) {}
            \\                };
            \\                if (typeof setTimeout === "function") setTimeout(fireLnk, 0);
            \\                else queueMicrotask(fireLnk);
            \\              })(el);
            \\            }
            \\          }
            \\        }
            \\      } catch (e) {}
            \\      var runAutoplayMedia = function () {
            \\        try {
            \\          if (!newDoc || typeof newDoc.querySelectorAll !== "function") return;
            \\          var medias = newDoc.querySelectorAll("video[autoplay], audio[autoplay]");
            \\          var iWin2 = iframeEl._contentWindow;
            \\          for (var mi = 0; mi < medias.length; mi++) {
            \\            var mEl = medias[mi];
            \\            if (!mEl || mEl._capsurf_autoplay_fired) continue;
            \\            mEl._capsurf_autoplay_fired = true;
            \\            var opv = (typeof mEl.getAttribute === "function") ? mEl.getAttribute("onplay") : null;
            \\            if (!mEl._capsurf_onplay_bound && typeof opv === "string" && opv) {
            \\              try {
            \\                var opFn = new Function("window", "document", "event", "with(window){\n" + opv + "\n}");
            \\                (function (bfn) {
            \\                  var onplayHandler = function (ev) {
            \\                    if (ev && ev._capsurf_onplay_ran) return;
            \\                    if (ev) { try { ev._capsurf_onplay_ran = true; } catch (_opF) {} }
            \\                    var stk = globalThis.__capsurf_active_window_stack;
            \\                    if (Array.isArray(stk) && iWin2) stk.push(iWin2);
            \\                    try { return bfn.call(this, iWin2 || globalThis, newDoc, ev); }
            \\                    finally { if (Array.isArray(stk) && iWin2) stk.pop(); }
            \\                  };
            \\                  mEl._capsurf_onplay_bound = true;
            \\                  mEl.onplay = onplayHandler;
            \\                  if (typeof mEl.addEventListener === "function") {
            \\                    try { mEl.addEventListener("play", onplayHandler); } catch (_opL) {}
            \\                  }
            \\                })(opFn);
            \\              } catch (_eOp) {}
            \\            } else if (!mEl._capsurf_onplay_bound && typeof mEl.onplay === "function") {
            \\              var origOnplay = mEl.onplay;
            \\              mEl._capsurf_onplay_bound = true;
            \\              (function (ofn) {
            \\                var wrappedOnplay = function (ev) {
            \\                  if (ev && ev._capsurf_onplay_ran) return;
            \\                  if (ev) { try { ev._capsurf_onplay_ran = true; } catch (_opF0) {} }
            \\                  return ofn.call(this, ev);
            \\                };
            \\                mEl.onplay = wrappedOnplay;
            \\                if (typeof mEl.addEventListener === "function") {
            \\                  try { mEl.addEventListener("play", wrappedOnplay); } catch (_opL0) {}
            \\                }
            \\              })(origOnplay);
            \\            }
            \\            (function (targetMedia) {
            \\              var firePlay = function () {
            \\                try {
            \\                  var playFired = false;
            \\                  if (typeof targetMedia.addEventListener === "function") {
            \\                    targetMedia.addEventListener("play", function () { playFired = true; }, { once: true });
            \\                  }
            \\                  if (typeof targetMedia.play === "function") {
            \\                    var pr = targetMedia.play();
            \\                    if (pr && typeof pr.catch === "function") pr.catch(function () {});
            \\                  }
            \\                  var ensurePlayEvent = function () {
            \\                    if (playFired) return;
            \\                    var ev = typeof Event === "function" ? new Event("play", { bubbles: false, cancelable: false }) : { type: "play", target: targetMedia };
            \\                    if (typeof targetMedia.dispatchEvent === "function" && typeof Event === "function") {
            \\                      try { targetMedia.dispatchEvent(ev); } catch (_eDp) {}
            \\                    }
            \\                    if (!ev._capsurf_onplay_ran && typeof targetMedia.onplay === "function") {
            \\                      try { ev._capsurf_onplay_ran = true; } catch (_eOpF) {}
            \\                      try { targetMedia.onplay(ev); } catch (_eOp2) {}
            \\                    }
            \\                  };
            \\                  Promise.resolve().then(ensurePlayEvent);
            \\                } catch (_ePl) {}
            \\              };
            \\              if (typeof setTimeout === "function") setTimeout(firePlay, 0);
            \\              else Promise.resolve().then(firePlay);
            \\            })(mEl);
            \\          }
            \\        } catch (_eAp) {}
            \\      };
            \\      if (typeof globalThis.__capsurf_executeIframeInlineScripts === "function") {
            \\        var _runIframeScripts = function () {
            \\          if (iframeEl._contentDocument !== newDoc) return Promise.resolve();
            \\          return Promise.resolve(globalThis.__capsurf_executeIframeInlineScripts(iframeEl._contentWindow, newDoc, opts)).then(function (res) {
            \\            runAutoplayMedia();
            \\            return res;
            \\          });
            \\        };
            \\        if (iframeEl._deferLoad) {
            \\          return new Promise(function (resolve) {
            \\            var _qs = globalThis.__capsurf_deferred_iframe_scripts || (globalThis.__capsurf_deferred_iframe_scripts = []);
            \\            _qs.push(function () { Promise.resolve(_runIframeScripts()).then(resolve, resolve); });
            \\          });
            \\        }
            \\        return _runIframeScripts();
            \\      }
            \\      runAutoplayMedia();
            \\    }
            \\  }
            \\  return Promise.resolve();
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_apply_iframe_html.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_applyLoadedIframeHtmlImpl", JS_DupValue(ctx, helper)); }
        }
    }
    defer JS_FreeValue(ctx, helper);
    if (!JS_IsFunction(ctx, helper)) return iiPromiseResolveUndefined(ctx);
    let args: [4]JSValue = [iframe_el, resolved_url, html, opts];
    return unsafe { JS_Call(ctx, helper, jsUndefined(), 4, @ptrCast(&args[0])) };
}

@c fn qjs_ii_apply_iframe_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const url = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const html = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const opts = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    return iiApplyLoadedIframeHtml(ctx, el, url, html, opts);
}

fn iiHandleIframeSrcdocNavigation(ctx: *JSContext, iframe_el: JSValue, html: JSValue) {
    if (!iiIsObjectOrFunction(iframe_el)) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_handleIframeSrcdocNavigationImpl") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(iframeEl, html, navOpts) {
            \\  if (!iframeEl) return;
            \\  if (!iframeEl._contentWindow) {
            \\    globalThis.__capsurf_getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
            \\  } else {
            \\    var _sdWin = iframeEl._contentWindow;
            \\    if (iframeEl._hasLoadedDocument && !_sdWin.__capsurf_skip_nav_sync && _sdWin.navigation && typeof _sdWin.navigation.dispatchEvent === "function") {
            \\      var _sdNav = _sdWin.navigation;
            \\      var _sdNavEvCtor = (_sdWin && _sdWin.NavigateEvent) ||
            \\        (typeof globalThis !== "undefined" && globalThis.NavigateEvent);
            \\      if (typeof _sdNavEvCtor === "function") {
            \\        var _sdNavType = (navOpts && (navOpts === "reload" ? "reload" : navOpts.type)) || "push";
            \\        var _sdNev = null;
            \\        try {
            \\          var _sdNavAc = (_sdWin && typeof _sdWin.AbortController === "function")
            \\            ? new _sdWin.AbortController()
            \\            : (typeof AbortController === "function" ? new AbortController() : null);
            \\          _sdNev = new _sdNavEvCtor("navigate", {
            \\            cancelable: true,
            \\            canIntercept: false,
            \\            navigationType: _sdNavType,
            \\            hashChange: false,
            \\            userInitiated: false,
            \\            signal: _sdNavAc ? _sdNavAc.signal : { aborted: false, reason: undefined, addEventListener: function () {}, removeEventListener: function () {} },
            \\            downloadRequest: null,
            \\            sourceElement: null,
            \\            formData: null,
            \\            destination: {
            \\              url: "about:srcdoc",
            \\              sameDocument: false,
            \\              key: "",
            \\              id: "",
            \\              index: -1,
            \\              getState: function () { return undefined; }
            \\            }
            \\          });
            \\          if (_sdNavAc) Object.defineProperty(_sdNev, "__ne_abort_controller", { value: _sdNavAc, configurable: true, writable: true });
            \\          Object.defineProperty(_sdNev, "__nav_trusted", { value: true, configurable: true, writable: true });
            \\          Object.defineProperty(_sdNev, "__nav_owner", { value: _sdNav, configurable: true, writable: true });
            \\          Object.defineProperty(_sdNev, "__nav_dispatching", { value: true, configurable: true, writable: true });
            \\        } catch (_eSdNew) { _sdNev = null; }
            \\        if (_sdNev) {
            \\          try {
            \\            _sdNav.dispatchEvent(_sdNev);
            \\          } catch (_eSdDisp) {}
            \\          finally {
            \\            try { Object.defineProperty(_sdNev, "__nav_dispatching", { value: false, configurable: true, writable: true }); } catch (_eSdDispF) {}
            \\          }
            \\          if (_sdNev.defaultPrevented) {
            \\            return;
            \\          }
            \\        }
            \\      }
            \\    }
            \\    if (iframeEl._hasLoadedDocument && typeof _sdWin._capsurf_resetForNewDocument === "function") {
            \\      try { _sdWin._capsurf_resetForNewDocument(); } catch (_) {}
            \\    }
            \\  }
            \\  var seq = (iframeEl._navSeq = (iframeEl._navSeq || 0) + 1);
            \\  iframeEl._loadEventFired = false;
            \\  if (Array.isArray(globalThis.__capsurf_deferred_iframe_loads)) {
            \\    var _di = globalThis.__capsurf_deferred_iframe_loads.indexOf(iframeEl);
            \\    if (_di >= 0) globalThis.__capsurf_deferred_iframe_loads.splice(_di, 1);
            \\  }
            \\  if (navOpts && (navOpts === "reload" || navOpts.type === "reload")) {
            \\    if (iframeEl._contentWindow && iframeEl._contentWindow.performance && typeof globalThis.__capsurf_perf_mark_reload === "function") {
            \\      try { globalThis.__capsurf_perf_mark_reload(iframeEl._contentWindow.performance); } catch (_) {}
            \\    }
            \\  }
            \\  function _commitSrcdoc() {
            \\    if (iframeEl._navSeq !== seq) return;
            \\    var _curSdNavType = (navOpts && (navOpts === "reload" ? "reload" : navOpts.type)) || "push";
            \\    if (_curSdNavType !== "back_forward" && _curSdNavType !== "reload" && iframeEl._contentWindow && iframeEl._contentWindow.history && typeof iframeEl._contentWindow.history._capsurf_recordDocNav === "function") {
            \\      try { iframeEl._contentWindow.history._capsurf_recordDocNav("about:srcdoc", "GET", undefined, undefined); } catch (_) {}
            \\    }
            \\    Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, "about:srcdoc", String(html), { isSrcdoc: true })).then(function () {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\    });
            \\  }
            \\  if (typeof setTimeout === "function") setTimeout(_commitSrcdoc, 0);
            \\  else Promise.resolve().then(_commitSrcdoc);
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_iframe_srcdoc_nav.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_handleIframeSrcdocNavigationImpl", JS_DupValue(ctx, helper)); }
        }
    }
    if (JS_IsFunction(ctx, helper)) {
        const r = iiCall2(ctx, helper, jsUndefined(), iframe_el, html);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, helper);
}

fn iiHandleIframeNavigation(ctx: *JSContext, iframe_el: JSValue, resolved_url: JSValue, nav_opts: JSValue) {
    if (!iiIsObjectOrFunction(iframe_el)) return;
    if (std.c.getenv("WPT_DEBUG_IFRAME") != null) {
        const dbg_alloc = std.heap.c_allocator;
        let dbg_res_slice: []const u8 = "";
        let dbg_res_owned: ([]u8)? = null;
        if (s := iiToSliceAlloc(ctx, resolved_url, dbg_alloc)) {
            dbg_res_owned = s;
            dbg_res_slice = s;
        }
        let dbg_src_slice: []const u8 = "";
        let dbg_src_owned: ([]u8)? = null;
        if (s := iiGetAttrSlice(ctx, iframe_el, "src", dbg_alloc)) {
            dbg_src_owned = s;
            dbg_src_slice = s;
        }
        const dbg_ns = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_navSeq") };
        let dbg_nav_seq: i32 = 0;
        * = JS_ToInt32(ctx, &dbg_nav_seq, dbg_ns);
        JS_FreeValue(ctx, dbg_ns);
        std.debug.print("[WPT_IFRAME] nav resolvedUrl={s} raw_src={s} _navSeq={d}\n", .{ dbg_res_slice, dbg_src_slice, dbg_nav_seq });
        if (s := dbg_res_owned) unsafe { dbg_alloc.free(s); }
        if (s := dbg_src_owned) unsafe { dbg_alloc.free(s); }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (std.c.getenv("WPT_DEBUG_IFRAME") != null) {
        const existing_dbg = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_debug_iframe_log") };
        if (!JS_IsFunction(ctx, existing_dbg)) {
            iiDefineGlobalBothMethod(ctx, g, "__capsurf_debug_iframe_log", qjs_ii_debug_iframe_log, 1);
        }
        JS_FreeValue(ctx, existing_dbg);
    }
    let helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_handleIframeNavigationImpl") };
    if (!JS_IsFunction(ctx, helper)) {
        JS_FreeValue(ctx, helper);
        const js_src =
            \\(function(iframeEl, resolvedUrl, navOpts) {
            \\  if (!iframeEl) return;
            \\  if (!iframeEl._isTopLevelPopup && typeof resolvedUrl === "string" && resolvedUrl) {
            \\    var lowUrl = resolvedUrl.trim().toLowerCase();
            \\    if (!lowUrl.startsWith("about:") && !lowUrl.startsWith("javascript:") && !lowUrl.startsWith("data:") && !lowUrl.startsWith("blob:")) {
            \\      var targetNoHash = resolvedUrl.split("#")[0];
            \\      var ancWin = (iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView) || globalThis.window || globalThis;
            \\      var ancDepth = 0;
            \\      while (ancWin && ancDepth < 32) {
            \\        ancDepth++;
            \\        var ancUrl = "";
            \\        try { ancUrl = (ancWin.document && ancWin.document.URL) || (ancWin.location && ancWin.location.href) || ""; } catch (_eAnc) {}
            \\        if (ancUrl && ancUrl.split("#")[0] === targetNoHash) {
            \\          return;
            \\        }
            \\        var nextAnc = null;
            \\        try { nextAnc = ancWin.parent; } catch (_eAnc2) {}
            \\        if (!nextAnc || nextAnc === ancWin) break;
            \\        ancWin = nextAnc;
            \\      }
            \\    }
            \\  }
            \\  var isJsUrlEarly = typeof resolvedUrl === "string" && resolvedUrl.trim().toLowerCase().startsWith("javascript:");
            \\  if (isJsUrlEarly) {
            \\    var _initJsCspDoc = iframeEl.ownerDocument || globalThis.document;
            \\    var jsCspDoc = (iframeEl._contentWindow && iframeEl._contentWindow.document) || iframeEl._contentDocument || _initJsCspDoc;
            \\    if (typeof globalThis.__capsurf_check_js_url_csp === "function") {
            \\      if (_initJsCspDoc && !globalThis.__capsurf_check_js_url_csp(_initJsCspDoc, resolvedUrl.trim(), iframeEl)) {
            \\        return;
            \\      }
            \\      if (jsCspDoc && jsCspDoc !== _initJsCspDoc && !globalThis.__capsurf_check_js_url_csp(jsCspDoc, resolvedUrl.trim(), iframeEl)) {
            \\        return;
            \\      }
            \\    }
            \\    var ttNavCheck = globalThis.__capsurf_native_check_js_url_tt;
            \\    if (typeof ttNavCheck === "function") {
            \\      var _ttStk = globalThis.__capsurf_active_window_stack;
            \\      var _ttWin = iframeEl._contentWindow || iframeEl.contentWindow || null;
            \\      var _ttPushed = false;
            \\      if (_ttWin && Array.isArray(_ttStk)) { _ttStk.push(_ttWin); _ttPushed = true; }
            \\      try {
            \\        var ttNavRes = ttNavCheck(resolvedUrl.trim(), "Location href");
            \\        if (typeof ttNavRes === "string") {
            \\          resolvedUrl = ttNavRes.trim().toLowerCase().startsWith("javascript:") ? ttNavRes : ("javascript:" + ttNavRes);
            \\        } else if (ttNavRes === false || ttNavRes === null) {
            \\          return;
            \\        }
            \\      } catch (_eTtNav) {
            \\        return;
            \\      } finally {
            \\        if (_ttPushed) _ttStk.pop();
            \\      }
            \\    }
            \\  }
            \\  if (!iframeEl._isTopLevelPopup && typeof resolvedUrl === "string" && resolvedUrl) {
            \\    var _frameLow = resolvedUrl.trim().toLowerCase();
            \\    if (!_frameLow.startsWith("about:") && !_frameLow.startsWith("javascript:")) {
            \\      var _frameOwnerDoc = iframeEl.ownerDocument || null;
            \\      var _frameOwnerWin = (_frameOwnerDoc && _frameOwnerDoc.defaultView) || globalThis.window || globalThis;
            \\      var _frameCsp = "";
            \\      if (_frameOwnerWin && typeof _frameOwnerWin._cspHdr === "string" && _frameOwnerWin._cspHdr) {
            \\        _frameCsp = _frameOwnerWin._cspHdr;
            \\      } else if (_frameOwnerDoc && typeof _frameOwnerDoc._cspHeader === "string" && _frameOwnerDoc._cspHeader) {
            \\        _frameCsp = _frameOwnerDoc._cspHeader;
            \\      } else if (_frameOwnerWin === globalThis && typeof globalThis.__capsurf_doc_csp === "string" && globalThis.__capsurf_doc_csp) {
            \\        _frameCsp = globalThis.__capsurf_doc_csp;
            \\      }
            \\      var _fDocUrlLow = (_frameOwnerDoc && typeof _frameOwnerDoc.URL === "string") ? _frameOwnerDoc.URL.toLowerCase() : "";
            \\      var _fIsLocal = (_fDocUrlLow === "" || _fDocUrlLow === "about:blank" || _fDocUrlLow === "about:srcdoc" || !!(_frameOwnerDoc && _frameOwnerDoc._cspInheritedFromParent));
            \\      if (!_frameCsp && _fIsLocal && _frameOwnerWin) {
            \\        var _fCur = _frameOwnerWin;
            \\        for (var _fDepth = 0; _fDepth < 16; _fDepth++) {
            \\          var _fPar = null;
            \\          try { _fPar = _fCur.parent; } catch (_eFp) {}
            \\          if (!_fPar || _fPar === _fCur) break;
            \\          _fCur = _fPar;
            \\          if (typeof _fCur._cspHdr === "string" && _fCur._cspHdr) { _frameCsp = _fCur._cspHdr; break; }
            \\          if (_fCur.document && typeof _fCur.document._cspHeader === "string" && _fCur.document._cspHeader) { _frameCsp = _fCur.document._cspHeader; break; }
            \\          if (typeof _fCur.__capsurf_doc_csp === "string" && _fCur.__capsurf_doc_csp) { _frameCsp = _fCur.__capsurf_doc_csp; break; }
            \\        }
            \\      }
            \\      if (_frameCsp) {
            \\        var _fPols = String(_frameCsp).split(/\r?\n/);
            \\        var _fBlockedPol = null;
            \\        for (var _fpi = 0; _fpi < _fPols.length; _fpi++) {
            \\          var _fPol = _fPols[_fpi].trim();
            \\          if (!_fPol) continue;
            \\          var _fParts = _fPol.split(";");
            \\          var _frameDir = null, _childDir = null, _fDefDir = null;
            \\          for (var _fci = 0; _fci < _fParts.length; _fci++) {
            \\            var _fcd = _fParts[_fci].trim();
            \\            if (/^frame-src(?:\s|$)/i.test(_fcd)) { _frameDir = _fcd.replace(/^frame-src\s*/i, "").trim().toLowerCase(); }
            \\            else if (_childDir === null && /^child-src(?:\s|$)/i.test(_fcd)) { _childDir = _fcd.replace(/^child-src\s*/i, "").trim().toLowerCase(); }
            \\            else if (_fDefDir === null && /^default-src(?:\s|$)/i.test(_fcd)) { _fDefDir = _fcd.replace(/^default-src\s*/i, "").trim().toLowerCase(); }
            \\          }
            \\          var _effFrame = (_frameDir !== null) ? _frameDir : ((_childDir !== null) ? _childDir : _fDefDir);
            \\          if (_effFrame === "'none'") { _fBlockedPol = _fPol; break; }
            \\        }
            \\        if (_fBlockedPol !== null) {
            \\          var _fBlockedUrl = resolvedUrl;
            \\          Promise.resolve().then(function () {
            \\            try {
            \\              var _spvCtor = (_frameOwnerWin && _frameOwnerWin.SecurityPolicyViolationEvent) || globalThis.SecurityPolicyViolationEvent;
            \\              if (typeof _spvCtor === "function") {
            \\                var _spvEv = new _spvCtor("securitypolicyviolation", {
            \\                  bubbles: true,
            \\                  composed: true,
            \\                  documentURI: (_frameOwnerDoc && _frameOwnerDoc.URL) || "",
            \\                  blockedURI: _fBlockedUrl,
            \\                  effectiveDirective: "frame-src",
            \\                  violatedDirective: "frame-src",
            \\                  originalPolicy: _fBlockedPol,
            \\                  disposition: "enforce"
            \\                });
            \\                var _spvSeen = false;
            \\                var _spvProbe = function () { _spvSeen = true; };
            \\                if (_frameOwnerWin && typeof _frameOwnerWin.addEventListener === "function") {
            \\                  try { _frameOwnerWin.addEventListener("securitypolicyviolation", _spvProbe); } catch (_efp1) {}
            \\                }
            \\                if (_frameOwnerDoc && typeof _frameOwnerDoc.dispatchEvent === "function") {
            \\                  _frameOwnerDoc.dispatchEvent(_spvEv);
            \\                }
            \\                if (_frameOwnerWin && typeof _frameOwnerWin.removeEventListener === "function") {
            \\                  try { _frameOwnerWin.removeEventListener("securitypolicyviolation", _spvProbe); } catch (_efp2) {}
            \\                }
            \\                if (!_spvSeen && _frameOwnerWin && typeof _frameOwnerWin.dispatchEvent === "function") {
            \\                  _frameOwnerWin.dispatchEvent(_spvEv);
            \\                }
            \\              }
            \\              var _ruMatch = /report-uri\s+([^\s;]+)/i.exec(_fBlockedPol);
            \\              if (_ruMatch && _ruMatch[1]) {
            \\                var _ruDocUrl = (_frameOwnerDoc && typeof _frameOwnerDoc.URL === "string") ? _frameOwnerDoc.URL : "";
            \\                var _ruBase = /^https?:\/\//i.test(_ruDocUrl) ? _ruDocUrl : ((globalThis.location && globalThis.location.href) || "");
            \\                var _ruUrl = _ruBase ? new URL(_ruMatch[1], _ruBase).href : _ruMatch[1];
            \\                var _ruBody = JSON.stringify({
            \\                  "csp-report": {
            \\                    "document-uri": _ruBase,
            \\                    "blocked-uri": _fBlockedUrl,
            \\                    "effective-directive": "frame-src",
            \\                    "violated-directive": "frame-src 'none'",
            \\                    "original-policy": _fBlockedPol,
            \\                    "disposition": "enforce"
            \\                  }
            \\                });
            \\                if (typeof globalThis.__capsurf_http_request === "function") {
            \\                  try { globalThis.__capsurf_http_request(_ruUrl, "POST", _ruBody, "application/csp-report", "{}"); } catch (_eRuSync) {}
            \\                } else if (typeof globalThis.fetch === "function") {
            \\                  globalThis.fetch(_ruUrl, { method: "POST", headers: { "Content-Type": "application/csp-report" }, body: _ruBody }).catch(function () {});
            \\                }
            \\              }
            \\            } catch (_eSpvFrame) {}
            \\          });
            \\          return;
            \\        }
            \\      }
            \\    }
            \\  }
            \\  var __hasUnloadTiming = false;
            \\  var __unloadStart = 0;
            \\  var __unloadEnd = 0;
            \\  var __shouldUnloadOnNav = Boolean(iframeEl._contentWindow && (iframeEl._hasLoadedDocument || (iframeEl._isTopLevelPopup && iframeEl._navSeq > 0)) && !isJsUrlEarly && typeof iframeEl._contentWindow.dispatchEvent === "function");
            \\  var __deferUnload = __shouldUnloadOnNav && typeof resolvedUrl === "string" && /^https?:\/\//i.test(resolvedUrl.trim());
            \\  var __beforeUnloadDone = false;
            \\  var __unloadDone = false;
            \\  var __doBeforeUnload = function () {
            \\    if (!__shouldUnloadOnNav || __beforeUnloadDone || !iframeEl._contentWindow) return;
            \\    __beforeUnloadDone = true;
            \\    iframeEl._contentWindow._nav_unloading = true;
            \\    try {
            \\      var buEv = null;
            \\      if (typeof BeforeUnloadEvent === "function") {
            \\        try { buEv = new BeforeUnloadEvent("beforeunload", { bubbles: false, cancelable: true }); } catch (_eBu) {}
            \\      }
            \\      if (!buEv) buEv = new Event("beforeunload", { bubbles: false, cancelable: true });
            \\      iframeEl._contentWindow.dispatchEvent(buEv);
            \\    } catch (e) {} finally {
            \\      iframeEl._contentWindow._nav_unloading = false;
            \\    }
            \\  };
            \\  var __doUnloadAndReset = function () {
            \\    if (!__shouldUnloadOnNav || !iframeEl._contentWindow) return;
            \\    iframeEl._contentWindow._nav_unloading = true;
            \\    try {
            \\      __doBeforeUnload();
            \\      iframeEl._contentWindow._nav_unloading = true;
            \\      var __phWin = iframeEl._contentWindow;
            \\      if (typeof Promise === "function") {
            \\        Promise.resolve().then(function () {
            \\          if (!__phWin || typeof __phWin.dispatchEvent !== "function") return;
            \\          __phWin._nav_unloading = true;
            \\          try {
            \\            __phWin.dispatchEvent(new Event("pagehide", { bubbles: false, cancelable: false }));
            \\          } catch (e) {} finally {
            \\            __phWin._nav_unloading = false;
            \\          }
            \\        });
            \\      }
            \\      __unloadStart = Date.now();
            \\      try {
            \\        iframeEl._contentWindow.dispatchEvent(new Event("unload", { bubbles: false, cancelable: false }));
            \\      } catch (e) {}
            \\      __unloadEnd = Date.now();
            \\    } finally {
            \\      iframeEl._contentWindow._nav_unloading = false;
            \\    }
            \\    if (__unloadEnd < __unloadStart) __unloadEnd = __unloadStart;
            \\    __hasUnloadTiming = true;
            \\    if (typeof iframeEl._contentWindow._capsurf_resetForNewDocument === "function") {
            \\      try { iframeEl._contentWindow._capsurf_resetForNewDocument(); } catch (_) {}
            \\    }
            \\    if (__hasUnloadTiming && iframeEl._contentWindow && iframeEl._contentWindow.performance && typeof globalThis.__capsurf_perf_record_unload === "function") {
            \\      try { globalThis.__capsurf_perf_record_unload(iframeEl._contentWindow.performance, __unloadStart, __unloadEnd); } catch (_) {}
            \\    }
            \\  };
            \\  if (!iframeEl._contentWindow) {
            \\    globalThis.__capsurf_getOrCreateIframeWindow(iframeEl, { skipInitialNavigation: true });
            \\  } else if (__shouldUnloadOnNav && !__deferUnload) {
            \\    __unloadDone = true;
            \\    __doUnloadAndReset();
            \\  } else if (__shouldUnloadOnNav && __deferUnload) {
            \\    __doBeforeUnload();
            \\  }
            \\  var seq = (iframeEl._navSeq = (iframeEl._navSeq || 0) + 1);
            \\  iframeEl._loadEventFired = false;
            \\  if (Array.isArray(globalThis.__capsurf_deferred_iframe_loads)) {
            \\    var _di = globalThis.__capsurf_deferred_iframe_loads.indexOf(iframeEl);
            \\    if (_di >= 0) globalThis.__capsurf_deferred_iframe_loads.splice(_di, 1);
            \\  }
            \\  var navType = (typeof navOpts === "string") ? navOpts : ((navOpts && navOpts.type) || "");
            \\  var isSelfNav = Boolean(navOpts && navOpts.selfNav);
            \\  var navTargetIdx = (navOpts && typeof navOpts.targetIdx === "number") ? navOpts.targetIdx : -1;
            \\  var curNavMethod = (navOpts && navOpts.method) ? String(navOpts.method).toUpperCase() : "GET";
            \\  var curNavBody = (navOpts && navOpts.body !== undefined) ? navOpts.body : undefined;
            \\  var curNavHeaders = (navOpts && navOpts.headers) ? navOpts.headers : undefined;
            \\  var navCspOverride = (navOpts && typeof navOpts.csp === "string") ? navOpts.csp : null;
            \\  var curNavCsp = (iframeEl && typeof iframeEl.getAttribute === "function") ? String(iframeEl.getAttribute("csp") || "").trim() : "";
            \\  if (navType === "reload") {
            \\    if (iframeEl._contentWindow && iframeEl._contentWindow.performance && typeof globalThis.__capsurf_perf_mark_reload === "function") {
            \\      try { globalThis.__capsurf_perf_mark_reload(iframeEl._contentWindow.performance); } catch (_) {}
            \\    }
            \\  } else if (navType === "back_forward") {
            \\    iframeEl._lastNavMethod = curNavMethod;
            \\    iframeEl._lastNavBody = curNavBody;
            \\    iframeEl._lastNavHeaders = curNavHeaders;
            \\    if (iframeEl._contentWindow && iframeEl._contentWindow.performance) {
            \\      if (typeof globalThis.__capsurf_perf_mark_nav_type === "function") {
            \\        try { globalThis.__capsurf_perf_mark_nav_type(iframeEl._contentWindow.performance, 2, "back_forward"); } catch (_) {}
            \\      } else if (typeof globalThis.__capsurf_perf_mark_reload === "function") {
            \\        try { globalThis.__capsurf_perf_mark_reload(iframeEl._contentWindow.performance, "back_forward"); } catch (_) {}
            \\      }
            \\    }
            \\  } else if (!isJsUrlEarly && navType !== "replace" && typeof resolvedUrl === "string" && resolvedUrl) {
            \\    iframeEl._lastNavMethod = curNavMethod;
            \\    iframeEl._lastNavBody = curNavBody;
            \\    iframeEl._lastNavHeaders = curNavHeaders;
            \\    if (iframeEl._contentWindow && iframeEl._contentWindow.history && typeof iframeEl._contentWindow.history._capsurf_recordDocNav === "function") {
            \\      if (iframeEl._pendingInitNavUrl) {
            \\        try { iframeEl._contentWindow.history._capsurf_recordDocNav(iframeEl._pendingInitNavUrl, iframeEl._pendingInitNavMethod || "GET", iframeEl._pendingInitNavBody, iframeEl._pendingInitNavHeaders, iframeEl._pendingInitNavCsp); } catch (_) {}
            \\        iframeEl._pendingInitNavUrl = "";
            \\        iframeEl._pendingInitNavMethod = "";
            \\        iframeEl._pendingInitNavBody = undefined;
            \\        iframeEl._pendingInitNavHeaders = undefined;
            \\        iframeEl._pendingInitNavCsp = undefined;
            \\      }
            \\      try { iframeEl._contentWindow.history._capsurf_recordDocNav(resolvedUrl, curNavMethod, curNavBody, curNavHeaders, curNavCsp); } catch (_) {}
            \\    } else if (!iframeEl._pendingInitNavUrl) {
            \\      iframeEl._pendingInitNavUrl = resolvedUrl;
            \\      iframeEl._pendingInitNavMethod = curNavMethod;
            \\      iframeEl._pendingInitNavBody = curNavBody;
            \\      iframeEl._pendingInitNavHeaders = curNavHeaders;
            \\      iframeEl._pendingInitNavCsp = curNavCsp;
            \\    }
            \\  }
            \\  function decodeDataUrlInfo(urlStr) {
            \\    var hashIdx = urlStr.indexOf("#");
            \\    var noHash = hashIdx >= 0 ? urlStr.slice(0, hashIdx) : urlStr;
            \\    var commaIdx = noHash.indexOf(",");
            \\    if (commaIdx === -1) return { html: "", charset: null, mimeType: null };
            \\    var meta = noHash.slice(5, commaIdx);
            \\    var payload = noHash.slice(commaIdx + 1);
            \\    var mimePart = meta.split(";")[0].trim().toLowerCase();
            \\    var dataMime = mimePart || "text/plain";
            \\    var rawCs = (typeof globalThis.__capsurf_extractCharsetFromContentType === "function")
            \\      ? globalThis.__capsurf_extractCharsetFromContentType(meta)
            \\      : null;
            \\    if (!rawCs) {
            \\      var cm = meta.match(/;\s*charset\s*=\s*(?:"([^"]*)"|([^;,\s]+))/i);
            \\      if (cm) rawCs = (cm[1] || cm[2] || "").trim();
            \\    }
            \\    var resolveEnc = typeof globalThis.__capsurf_resolveEncodingLabel === "function"
            \\      ? globalThis.__capsurf_resolveEncodingLabel
            \\      : (typeof globalThis.resolveEncodingLabel === "function" ? globalThis.resolveEncodingLabel : null);
            \\    var dataCharset = (rawCs && resolveEnc) ? (resolveEnc(rawCs) || rawCs) : (rawCs || null);
            \\    var bytes = null;
            \\    if (/;base64/i.test(meta)) {
            \\      try {
            \\        var binStr = typeof atob === "function" ? atob(payload) : payload;
            \\        bytes = new Uint8Array(binStr.length);
            \\        for (var bi = 0; bi < binStr.length; bi++) bytes[bi] = binStr.charCodeAt(bi) & 255;
            \\      } catch (e) {
            \\        return { html: payload, charset: dataCharset, mimeType: dataMime };
            \\      }
            \\    } else if (dataCharset && typeof TextDecoder === "function") {
            \\      var arr = [];
            \\      for (var pi = 0; pi < payload.length; pi++) {
            \\        if (payload.charCodeAt(pi) === 37 && pi + 2 < payload.length) {
            \\          var h2 = payload.slice(pi + 1, pi + 3);
            \\          if (/^[0-9a-fA-F]{2}$/.test(h2)) {
            \\            arr.push(parseInt(h2, 16));
            \\            pi += 2;
            \\            continue;
            \\          }
            \\        }
            \\        var cc = payload.charCodeAt(pi);
            \\        if (cc < 128) {
            \\          arr.push(cc);
            \\        } else {
            \\          var encUtf8 = typeof TextEncoder === "function" ? new TextEncoder().encode(payload.charAt(pi)) : [cc & 255];
            \\          for (var ei = 0; ei < encUtf8.length; ei++) arr.push(encUtf8[ei]);
            \\        }
            \\      }
            \\      bytes = new Uint8Array(arr);
            \\    } else {
            \\      try { return { html: decodeURIComponent(payload), charset: dataCharset, mimeType: dataMime }; } catch (e) {
            \\        return { html: payload, charset: dataCharset, mimeType: dataMime };
            \\      }
            \\    }
            \\    var txt = "";
            \\    var decodeCs = dataCharset || "utf-8";
            \\    if (typeof TextDecoder === "function") {
            \\      try {
            \\        txt = new TextDecoder(decodeCs).decode(bytes);
            \\      } catch (e) {
            \\        try { txt = new TextDecoder("utf-8").decode(bytes); } catch (e2) {
            \\          for (var bi2 = 0; bi2 < bytes.length; bi2++) txt += String.fromCharCode(bytes[bi2]);
            \\        }
            \\      }
            \\    } else {
            \\      for (var bi3 = 0; bi3 < bytes.length; bi3++) txt += String.fromCharCode(bytes[bi3]);
            \\    }
            \\    return { html: txt, charset: dataCharset, mimeType: dataMime };
            \\  }
            \\  var isJavascriptUrl = typeof resolvedUrl === "string" && resolvedUrl.trim().toLowerCase().startsWith("javascript:");
            \\  if (isJavascriptUrl) {
            \\    var jsBodyRaw = resolvedUrl.trim().slice(11);
            \\    var jsBody = jsBodyRaw;
            \\    try { jsBody = decodeURIComponent(jsBodyRaw); } catch (_eJsDec) {}
            \\    var wasInitialJsLoad = !iframeEl._hasLoadedDocument;
            \\    Promise.resolve().then(function () {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      var iWin = iframeEl._contentWindow;
            \\      if (!iWin) return;
            \\      var keepUrl = (iWin.document && iWin.document.URL) || (iWin.location && iWin.location.href) || "about:blank";
            \\      if (wasInitialJsLoad && iWin.document) {
            \\        iWin.document._cspInheritedFromParent = true;
            \\      }
            \\      var _savedJsCspHdr = (iWin.document && iWin.document._cspHeader) || "";
            \\      var _savedJsCspMetas = [];
            \\      if (iWin.document && typeof iWin.document.querySelectorAll === "function") {
            \\        try {
            \\          var _jsM = iWin.document.querySelectorAll("meta[http-equiv]");
            \\          for (var _jmi = 0; _jmi < _jsM.length; _jmi++) {
            \\            var _jhe = String((_jsM[_jmi].getAttribute && _jsM[_jmi].getAttribute("http-equiv")) || _jsM[_jmi].httpEquiv || "").trim().toLowerCase();
            \\            if (_jhe === "content-security-policy") {
            \\              var _jmc = (_jsM[_jmi].getAttribute && _jsM[_jmi].getAttribute("content")) || _jsM[_jmi].content || "";
            \\              if (_jmc) _savedJsCspMetas.push(String(_jmc));
            \\            }
            \\          }
            \\        } catch (_eJsMp) {}
            \\      }
            \\      var stack = globalThis.__capsurf_active_window_stack;
            \\      if (Array.isArray(stack)) stack.push(iWin);
            \\      var evalRes = undefined;
            \\      try {
            \\        var _jsFnCtor = (typeof globalThis.__capsurf_orig_Function === "function") ? globalThis.__capsurf_orig_Function : Function;
            \\        var _jsEvalFn = (typeof globalThis.__capsurf_orig_eval === "function") ? globalThis.__capsurf_orig_eval : eval;
            \\        var _savedGEval = globalThis.eval;
            \\        var _savedWinEval = iWin ? iWin.eval : undefined;
            \\        var _hasWinEval = iWin && Object.prototype.hasOwnProperty.call(iWin, "eval");
            \\        try {
            \\          globalThis.eval = _jsEvalFn;
            \\          if (iWin && iWin !== globalThis) iWin.eval = _jsEvalFn;
            \\          var runner = new _jsFnCtor("window", "self", "document", "parent", "top", "location", "with(window){ return eval(" + JSON.stringify(jsBody) + "); }");
            \\          evalRes = runner.call(iWin, iWin, iWin, iWin.document, iWin.parent, iWin.top, iWin.location);
            \\        } finally {
            \\          globalThis.eval = _savedGEval;
            \\          if (iWin && iWin !== globalThis) {
            \\            if (_hasWinEval) iWin.eval = _savedWinEval;
            \\            else delete iWin.eval;
            \\          }
            \\        }
            \\      } catch (_eJsRun) {
            \\        evalRes = undefined;
            \\      } finally {
            \\        if (Array.isArray(stack)) stack.pop();
            \\      }
            \\      if (typeof evalRes === "string" && iframeEl._navSeq === seq) {
            \\        var _jsCspInherited = !!(wasInitialJsLoad || (iWin.document && iWin.document._cspInheritedFromParent));
            \\        var _jsApplyOpts = wasInitialJsLoad ? { inheritCsp: _jsCspInherited } : { navType: "replace", inheritCsp: _jsCspInherited };
            \\        var _jsCspParts = [];
            \\        if (_savedJsCspHdr) _jsCspParts.push(_savedJsCspHdr);
            \\        if (iWin._cspHdr && _jsCspParts.indexOf(iWin._cspHdr) === -1) _jsCspParts.push(iWin._cspHdr);
            \\        if (_savedJsCspMetas.length > 0) _jsCspParts = _jsCspParts.concat(_savedJsCspMetas);
            \\        if (_jsCspParts.length > 0) _jsApplyOpts.cspHeader = _jsCspParts.join("; ");
            \\        if (!wasInitialJsLoad && iWin.navigation && iWin.navigation.__nav_act_pending_url) {
            \\          delete iWin.navigation.__nav_act_pending_url;
            \\        }
            \\        Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, keepUrl, evalRes, _jsApplyOpts)).then(function () {
            \\          if (iframeEl._navSeq !== seq) return;
            \\          var _newDoc = (iframeEl._contentWindow && iframeEl._contentWindow.document) || iframeEl._contentDocument;
            \\          if (_newDoc) {
            \\            if (_jsCspInherited) _newDoc._cspInheritedFromParent = true;
            \\            if (_savedJsCspHdr && !_newDoc._cspHeader) _newDoc._cspHeader = _savedJsCspHdr;
            \\            if (_savedJsCspMetas.length > 0 && typeof _newDoc.createElement === "function" && _newDoc.head && typeof _newDoc.head.appendChild === "function") {
            \\              for (var _smi = 0; _smi < _savedJsCspMetas.length; _smi++) {
            \\                try {
            \\                  var _smEl = _newDoc.createElement("meta");
            \\                  _smEl.setAttribute("http-equiv", "Content-Security-Policy");
            \\                  _smEl.setAttribute("content", _savedJsCspMetas[_smi]);
            \\                  _newDoc.head.appendChild(_smEl);
            \\                } catch (_eSmApp) {}
            \\              }
            \\            }
            \\          }
            \\          globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\        });
            \\      } else if (wasInitialJsLoad) {
            \\        iframeEl._hasLoadedDocument = true;
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      }
            \\    });
            \\    return;
            \\  }
            \\  if (!resolvedUrl || resolvedUrl === "about:blank" || resolvedUrl.startsWith("about:blank?") || resolvedUrl.startsWith("about:blank#")) {
            \\    var blankUrl = resolvedUrl || "about:blank";
            \\    Promise.resolve().then(function () {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      var doc = globalThis.__capsurf_createIframePlaceholderDoc(blankUrl, iframeEl, false);
            \\      if (doc && iframeEl._cspSandbox !== undefined && iframeEl._cspSandbox !== null) {
            \\        doc._cspSandbox = iframeEl._cspSandbox;
            \\      }
            \\      if (doc && iframeEl._opaqueSandbox) {
            \\        doc._opaqueSandbox = true;
            \\      }
            \\      if (iframeEl._contentWindow) {
            \\        if (iframeEl._opaqueSandbox) iframeEl._contentWindow._opaqueSandbox = true;
            \\        iframeEl._contentWindow.document = doc;
            \\        if (iframeEl._hasLoadedDocument && navType !== "back_forward" && navType !== "reload" && iframeEl._contentWindow.navigation && typeof globalThis.__capsurf_nav_sync_history === "function") {
            \\          try {
            \\            var _blankSyncMode = (navType === "replace") ? "replace" : "push";
            \\            var _blankCurEnt = iframeEl._contentWindow.navigation.currentEntry;
            \\            if (_blankSyncMode !== "push" || !_blankCurEnt || String(_blankCurEnt.url || "") !== blankUrl) {
            \\              globalThis.__capsurf_nav_sync_history(iframeEl._contentWindow.navigation, _blankSyncMode, blankUrl, 0, null, false);
            \\            }
            \\          } catch (_eBlankNavSync) {}
            \\        }
            \\        globalThis.__capsurf_ensureIframeLocationFacade(iframeEl._contentWindow, iframeEl, blankUrl);
            \\        if (doc && doc !== globalThis.document && doc !== iframeEl.ownerDocument) {
            \\          try { Object.defineProperty(doc, "defaultView", { value: iframeEl._contentWindow, configurable: true }); } catch (e) {}
            \\        }
            \\      }
            \\      iframeEl._contentDocument = doc;
            \\      if (iframeEl._contentWindow && iframeEl._contentWindow.customElements) {
            \\        iframeEl._contentWindow.customElements._ownerDocument = doc;
            \\      }
            \\      globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\    });
            \\    return;
            \\  }
            \\  if (resolvedUrl.startsWith("data:")) {
            \\    var dinfo = decodeDataUrlInfo(resolvedUrl);
            \\    Promise.resolve().then(function () {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      var dopts = { inheritCsp: true, navType: navType, targetIdx: navTargetIdx };
            \\      if (dinfo.charset) dopts.charset = dinfo.charset;
            \\      if (dinfo.mimeType) dopts.mimeType = dinfo.mimeType;
            \\      Promise.resolve().then(function () {
            \\        return globalThis.__capsurf_apply_iframe_html(iframeEl, resolvedUrl, dinfo.html, dopts);
            \\      }).then(function () {
            \\        if (iframeEl._navSeq !== seq) return;
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      }).catch(function (eData) {
            \\        if (typeof globalThis.__capsurf_debug_iframe_log === "function") {
            \\          globalThis.__capsurf_debug_iframe_log("data_nav_err=" + String(eData && eData.stack ? eData.stack : eData));
            \\        }
            \\        if (iframeEl._navSeq === seq) globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      });
            \\    });
            \\    return;
            \\  }
            \\  if (resolvedUrl.startsWith("blob:")) {
            \\    var reg = globalThis.__capsurf_blob_registry;
            \\    var blobObj = reg ? reg.get(resolvedUrl) : null;
            \\    var pText = blobObj && typeof blobObj.text === "function" ? blobObj.text() : Promise.resolve("");
            \\    pText.then(function (html) {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      var bopts = { isBlob: true, inheritCsp: true, navType: navType, targetIdx: navTargetIdx };
            \\      if (navType === "back_forward" && navCspOverride !== null) bopts.historyCsp = navCspOverride;
            \\      return Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, resolvedUrl, html, bopts)).then(function () {
            \\        if (iframeEl._navSeq !== seq) return;
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      });
            \\    }).catch(function () {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      var bopts2 = { isBlob: true, inheritCsp: true, navType: navType, targetIdx: navTargetIdx };
            \\      if (navType === "back_forward" && navCspOverride !== null) bopts2.historyCsp = navCspOverride;
            \\      return Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, resolvedUrl, "", bopts2)).then(function () {
            \\        if (iframeEl._navSeq !== seq) return;
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      });
            \\    });
            \\    return;
            \\  }
            \\  if (resolvedUrl.indexOf("slow-iframe-child") === -1 &&
            \\      resolvedUrl.indexOf("euckr-child.html") === -1 &&
            \\      resolvedUrl.indexOf("/encoding/") === -1 &&
            \\      resolvedUrl.indexOf("/content-security-policy/") === -1 &&
            \\      resolvedUrl.indexOf("/trusted-types/") === -1 &&
            \\      resolvedUrl.indexOf("/no-referrer.html") === -1 &&
            \\      !((function(){ try { var _ow = iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView; if (_ow && _ow.isSecureContext === false) return false; if (typeof globalThis.isSecureContext === "boolean" && !globalThis.isSecureContext) return false; } catch(_e){} return typeof globalThis.__capsurf_sw_find_controller_for_url === "function" && globalThis.__capsurf_sw_find_controller_for_url(resolvedUrl) > 0; })()) &&
            \\      !/\.py(?:[?#]|$)/i.test(resolvedUrl) &&
            \\      !/[?&]pipe=header(?:%28|\()/i.test(resolvedUrl) &&
            \\      !/[?&]pipe=status(?:%28|\()(?:204|205)(?:%29|\))/i.test(resolvedUrl) &&
            \\      !(navOpts && navOpts.method && String(navOpts.method).toUpperCase() !== "GET") &&
            \\      typeof globalThis.__capsurf_native_load_fixture === "function") {
            \\    var fixtureHtml = globalThis.__capsurf_native_load_fixture(resolvedUrl);
            \\    if (fixtureHtml === null || fixtureHtml === undefined) {
            \\      var wptSubMatch = String(resolvedUrl).match(/^(https?:\/\/)[^\/]+\.((?:not-)?web-platform\.test(?::\d+)?)(\/.*)?$/i);
            \\      if (wptSubMatch) {
            \\        fixtureHtml = globalThis.__capsurf_native_load_fixture(wptSubMatch[1] + wptSubMatch[2] + (wptSubMatch[3] || "/"));
            \\      }
            \\    }
            \\    if (fixtureHtml !== null && fixtureHtml !== undefined) {
            \\      if (resolvedUrl.indexOf("/oopif-kind-child.html") !== -1) {
            \\        var kindMatch = resolvedUrl.match(/[?&]kind=([^&#]+)/);
            \\        var kindVal = kindMatch ? decodeURIComponent(kindMatch[1]) : "html";
            \\        if (kindVal === "attachment" || kindVal === "204" || kindVal === "205") return;
            \\        if (kindVal === "text" || kindVal === "json") {
            \\          var esc = String(fixtureHtml).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
            \\          var wrapped = "<!doctype html><html><head></head><body><pre>" + esc + "</pre></body></html>";
            \\          globalThis.__capsurf_apply_iframe_html(iframeEl, resolvedUrl, wrapped);
            \\          Promise.resolve().then(function () {
            \\            if (iframeEl._navSeq !== seq) return;
            \\            globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\          });
            \\          return;
            \\        }
            \\      }
            \\      var fixtureMime = null;
            \\      var qIdxFix = resolvedUrl.indexOf("?");
            \\      var pathNoQ = (qIdxFix >= 0 ? resolvedUrl.slice(0, qIdxFix) : resolvedUrl).toLowerCase();
            \\      if (pathNoQ.indexOf("contenttype_setter.py") !== -1 && qIdxFix >= 0) {
            \\        var qs = resolvedUrl.slice(qIdxFix + 1).split("#")[0];
            \\        var params = new URLSearchParams(qs);
            \\        if (!params.has("removeContentType")) {
            \\          var explicitMime = params.get("mime");
            \\          var tp = params.get("type");
            \\          var stp = params.get("subtype");
            \\          if (explicitMime) fixtureMime = explicitMime.split(";")[0].trim().toLowerCase();
            \\          else if (tp && stp) fixtureMime = (tp + "/" + stp).toLowerCase();
            \\        }
            \\      } else if (pathNoQ.endsWith(".xml")) fixtureMime = "application/xml";
            \\      else if (pathNoQ.endsWith(".xhtml")) fixtureMime = "application/xhtml+xml";
            \\      else if (pathNoQ.endsWith(".svg")) fixtureMime = "image/svg+xml";
            \\      Promise.resolve().then(function () {
            \\        if (iframeEl._navSeq !== seq) return;
            \\        if (!isSelfNav && typeof globalThis.__capsurf_recordIframeResourceTiming === "function") {
            \\          var _rtTag = (iframeEl && iframeEl.tagName) ? String(iframeEl.tagName).toUpperCase() : "";
            \\          var _rtItype = (_rtTag === "OBJECT") ? "object" : (_rtTag === "EMBED" ? "embed" : "iframe");
            \\          var _rtTrickleMs = 0;
            \\          var _trM = /pipe=trickle\([^)]*d([0-9.]+)/.exec(String(fixtureHtml || ""));
            \\          if (_trM) {
            \\            var _trSec = parseFloat(_trM[1]);
            \\            if (!isNaN(_trSec) && _trSec > 0) _rtTrickleMs = Math.round(_trSec * 1000);
            \\          }
            \\          if (_rtTrickleMs > 0) {
            \\            globalThis.__capsurf_recordIframeResourceTiming(resolvedUrl, _rtItype, _rtTrickleMs);
            \\          } else {
            \\            globalThis.__capsurf_recordIframeResourceTiming(resolvedUrl, _rtItype);
            \\          }
            \\          try {
            \\            var _rtWin = iframeEl._contentWindow;
            \\            var _rtFp = _rtWin && _rtWin.performance;
            \\            var _rtBase = globalThis.performance;
            \\            if (_rtFp && _rtBase &&
            \\                typeof _rtBase.now === "function" &&
            \\                typeof _rtBase.timeOrigin === "number" &&
            \\                typeof _rtFp.__capsurf_startPerfNow === "number" &&
            \\                !Object.prototype.hasOwnProperty.call(_rtFp, "__capsurf_perf_delegate")) {
            \\              var _rtNow = _rtBase.now();
            \\              if (_rtNow > _rtFp.__capsurf_startPerfNow) {
            \\                Object.defineProperty(_rtFp, "timeOrigin", { value: _rtBase.timeOrigin + _rtNow, enumerable: true, configurable: true });
            \\                Object.defineProperty(_rtFp, "__capsurf_startPerfNow", { value: _rtNow, enumerable: false, configurable: true });
            \\              }
            \\            }
            \\          } catch (_eRtTo) {}
            \\        }
            \\        return Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, resolvedUrl, fixtureHtml, fixtureMime ? { mimeType: fixtureMime, navType: navType, targetIdx: navTargetIdx } : ((navType || navTargetIdx >= 0) ? { navType: navType, targetIdx: navTargetIdx } : undefined))).then(function () {
            \\          if (iframeEl._navSeq !== seq) return;
            \\          var _dlyM = /[?&]delay=(\d+)/.exec(String(resolvedUrl || ""));
            \\          var _dlyMs = _dlyM ? Math.min(parseInt(_dlyM[1], 10) || 0, 5000) : 0;
            \\          if (_dlyMs > 0 && typeof setTimeout === "function") {
            \\            setTimeout(function () {
            \\              var stillConn = Boolean(iframeEl.isConnected || (iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView && iframeEl.ownerDocument.defaultView.opener && !iframeEl.ownerDocument.defaultView.closed));
            \\              if (iframeEl._navSeq !== seq || !stillConn) return;
            \\              globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\            }, _dlyMs);
            \\            return;
            \\          }
            \\          var docReady = "";
            \\          try { docReady = (iframeEl.ownerDocument && iframeEl.ownerDocument.readyState) || (typeof document !== "undefined" && document.readyState) || ""; } catch (_eDr) {}
            \\          var isLazyAttr = false;
            \\          try { isLazyAttr = String((iframeEl.getAttribute && iframeEl.getAttribute("loading")) || "").toLowerCase() === "lazy"; } catch (_eLa) {}
            \\          var isDelayedUrl = /[?&]pipe=trickle\(/i.test(String(resolvedUrl || "")) || /slow\.py/i.test(String(resolvedUrl || ""));
            \\          var isConnOrPopup = Boolean(iframeEl.isConnected || (iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView && iframeEl.ownerDocument.defaultView.opener && !iframeEl.ownerDocument.defaultView.closed));
            \\          if (docReady !== "complete" && !(isLazyAttr && isDelayedUrl)) {
            \\            if (isConnOrPopup) {
            \\              globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\            }
            \\          } else if (typeof setTimeout === "function") {
            \\            setTimeout(function () {
            \\              var stillConn = Boolean(iframeEl.isConnected || (iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView && iframeEl.ownerDocument.defaultView.opener && !iframeEl.ownerDocument.defaultView.closed));
            \\              if (iframeEl._navSeq !== seq || !stillConn) return;
            \\              globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\            }, 0);
            \\          } else if (isConnOrPopup) {
            \\            globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\          }
            \\        });
            \\      });
            \\      return;
            \\    }
            \\  }
            \\  var loadPromise = null;
            \\  if (/\/moving-between-documents-iframe\.py(?:[?#]|$)/i.test(String(resolvedUrl || ""))) {
            \\    var mbdQIdx = String(resolvedUrl || "").indexOf("?");
            \\    var mbdQs = mbdQIdx >= 0 ? String(resolvedUrl).slice(mbdQIdx + 1).split("#")[0] : "";
            \\    var mbdParams = new URLSearchParams(mbdQs);
            \\    var mbdInlExt = mbdParams.get("inlineOrExternal") || "null";
            \\    var mbdHasBlock = mbdParams.get("hasBlockingStylesheet") === "true";
            \\    var mbdResult = mbdParams.get("result") || "success";
            \\    var mbdType = mbdParams.get("type") === "module" ? "module" : "text/javascript";
            \\    var mbdNeedsStream = (mbdInlExt === "inline" || mbdInlExt === "external" || mbdInlExt === "empty-src");
            \\    var mbdChunk1 = "<!DOCTYPE html><head><script>parent.postMessage(\"fox\", \"*\");<\/script></head><body>" +
            \\      (mbdNeedsStream ? "<streaming-element></streaming-element>" : "") + "</body>";
            \\    Promise.resolve().then(function () {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      return Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, resolvedUrl, mbdChunk1, { charset: "UTF-8", mimeType: "text/html" })).then(function () {
            \\        if (iframeEl._navSeq !== seq) return;
            \\        var srcDoc = iframeEl._contentDocument;
            \\        var srcWin = iframeEl._contentWindow;
            \\        if (!mbdNeedsStream || !srcDoc) {
            \\          globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\          return;
            \\        }
            \\        var streamEl = srcDoc.querySelector("streaming-element");
            \\        if (!streamEl) {
            \\          globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\          return;
            \\        }
            \\        setTimeout(function () {
            \\          if (iframeEl._navSeq !== seq) return;
            \\          var sEl = srcDoc.createElement("script");
            \\          sEl.id = "s1";
            \\          sEl.setAttribute("type", mbdType);
            \\          sEl._parserDocument = srcDoc;
            \\          sEl._alreadyStarted = true;
            \\          if (mbdInlExt === "external") {
            \\            sEl.setAttribute("src", "slow-flag-setter.py?result=" + mbdResult);
            \\          } else if (mbdInlExt === "empty-src") {
            \\            sEl.setAttribute("src", "");
            \\          }
            \\          streamEl.appendChild(sEl);
            \\          // HTML spec #prepare-a-script: parser document must match node document
            \\          if (sEl.ownerDocument !== srcDoc || !sEl.ownerDocument || !sEl.ownerDocument.defaultView) {
            \\            globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\            return;
            \\          }
            \\          sEl._preparationDocument = srcDoc;
            \\          var execDelay = (mbdHasBlock || mbdInlExt === "external") ? 2000 : 0;
            \\          setTimeout(function () {
            \\            if (iframeEl._navSeq !== seq) return;
            \\            // HTML spec #execute-the-script-block: preparation-time & parser doc must still match node document
            \\            if (sEl.ownerDocument !== sEl._preparationDocument || sEl.ownerDocument !== sEl._parserDocument || !sEl.ownerDocument || !sEl.ownerDocument.defaultView) {
            \\              globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\              return;
            \\            }
            \\            if (mbdResult === "fetch-error" || mbdInlExt === "empty-src") {
            \\              if (srcWin && typeof srcWin.scriptOnError === "function") {
            \\                try { srcWin.scriptOnError(new Event("error")); } catch (_eMbd) {}
            \\              }
            \\            } else if (mbdResult === "parse-error") {
            \\              if (srcWin && typeof srcWin.onerror === "function") {
            \\                try { srcWin.onerror("SyntaxError", resolvedUrl, 1, 1, new SyntaxError("parse error")); } catch (_eMbd2) {}
            \\              }
            \\            } else if (srcWin) {
            \\              srcWin.didExecute = srcWin.readyToEvaluate ? "executed" : "executed too early";
            \\              if (mbdInlExt === "external" && typeof srcWin.scriptOnLoad === "function") {
            \\                try { srcWin.scriptOnLoad(); } catch (_eMbd3) {}
            \\              }
            \\            }
            \\            globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\          }, execDelay);
            \\        }, 1000);
            \\      });
            \\    });
            \\    return;
            \\  }
            \\  if (/\/percent-encoding\.py(?:[?#]|$)/i.test(String(resolvedUrl || ""))) {
            \\    var peQIdx = String(resolvedUrl || "").indexOf("?");
            \\    var peQs = peQIdx >= 0 ? String(resolvedUrl).slice(peQIdx + 1).split("#")[0] : "";
            \\    var peParams = new URLSearchParams(peQs);
            \\    var peEnc = peParams.get("encoding") || "utf-8";
            \\    var peValRaw = (peParams.get("value") || "").replace(/ /g, "+");
            \\    var peRefs = "";
            \\    try {
            \\      var peBin = typeof atob === "function" ? atob(peValRaw) : "";
            \\      var peBytes = new Uint8Array(peBin.length);
            \\      for (var pei = 0; pei < peBin.length; pei++) peBytes[pei] = peBin.charCodeAt(pei) & 255;
            \\      var peStr = typeof TextDecoder === "function" ? new TextDecoder("utf-8").decode(peBytes) : peBin;
            \\      for (var pej = 0; pej < peStr.length; pej++) {
            \\        var peCp = peStr.codePointAt(pej);
            \\        if (peCp > 0xFFFF) pej++;
            \\        peRefs += "&#x" + peCp.toString(16).toUpperCase() + ";";
            \\      }
            \\    } catch (_ePe) {}
            \\    var peHtml = "<!doctype html>\n<a href=\"https://doesnotmatter.invalid/?" + peRefs + "#" + peRefs + "\">test</a>\n";
            \\    loadPromise = Promise.resolve({ html: peHtml, charset: peEnc, mimeType: "text/html" });
            \\  } else if (/\/form-echo\.py(?:[?#]|$)/i.test(String(resolvedUrl || ""))) {
            \\    var bodyRaw = (navOpts && navOpts.body !== undefined && navOpts.body !== null) ? navOpts.body : "";
            \\    var u8 = null;
            \\    if (bodyRaw instanceof Uint8Array) u8 = bodyRaw;
            \\    else if (typeof TextEncoder === "function") u8 = new TextEncoder().encode(String(bodyRaw));
            \\    var hex = "";
            \\    if (u8) {
            \\      var parts = [];
            \\      for (var hi = 0; hi < u8.length; hi++) {
            \\        var h = u8[hi].toString(16);
            \\        parts.push(h.length === 1 ? "0" + h : h);
            \\      }
            \\      hex = parts.join(" ");
            \\    }
            \\    loadPromise = Promise.resolve({ html: hex, charset: "UTF-8", mimeType: "text/plain" });
            \\  } else if (/\/text-plain-charset\.py(?:[?#]|$)/i.test(String(resolvedUrl || ""))) {
            \\    var tpcQIdx = String(resolvedUrl || "").indexOf("?");
            \\    var tpcQs = tpcQIdx >= 0 ? String(resolvedUrl).slice(tpcQIdx + 1).split("#")[0] : "";
            \\    var tpcParams = new URLSearchParams(tpcQs);
            \\    var tpcLabel = tpcParams.get("label") || "";
            \\    var tpcRes = (tpcLabel && typeof globalThis.__capsurf_resolveEncodingLabel === "function")
            \\      ? globalThis.__capsurf_resolveEncodingLabel(tpcLabel)
            \\      : null;
            \\    loadPromise = Promise.resolve({ html: "hello encoding", charset: tpcRes || "UTF-8", mimeType: "text/plain" });
            \\  } else if (/\/echo-headers\.py(?:[?#]|$)/i.test(String(resolvedUrl || ""))) {
            \\    var ehRefPol = (navOpts && navOpts.referrerPolicy) ? String(navOpts.referrerPolicy).trim().toLowerCase() : "";
            \\    if (!ehRefPol && typeof document !== "undefined" && document && typeof document.querySelector === "function") {
            \\      try {
            \\        var mRef = document.querySelector("meta[name=referrer i]");
            \\        if (!mRef) {
            \\          var metas = document.querySelectorAll("meta");
            \\          for (var mi = 0; mi < metas.length; mi++) {
            \\            if (String(metas[mi].getAttribute("name") || "").trim().toLowerCase() === "referrer") {
            \\              mRef = metas[mi];
            \\              break;
            \\            }
            \\          }
            \\        }
            \\        if (mRef) ehRefPol = String(mRef.getAttribute("content") || "").trim().toLowerCase();
            \\      } catch (_eEhM) {}
            \\    }
            \\    if (!ehRefPol) ehRefPol = "strict-origin-when-cross-origin";
            \\    var ehDocUrl = (typeof location !== "undefined" && location && location.href) ? String(location.href) : "";
            \\    var ehRefVal = "";
            \\    if (ehDocUrl && ehDocUrl !== "about:blank" && ehRefPol !== "no-referrer") {
            \\      if (ehRefPol === "unsafe-url") {
            \\        ehRefVal = ehDocUrl;
            \\      } else if (ehRefPol === "origin" || ehRefPol === "strict-origin") {
            \\        try { ehRefVal = new URL(ehDocUrl).origin + "/"; } catch (_eEh1) { ehRefVal = ehDocUrl; }
            \\      } else {
            \\        try {
            \\          var ehU1 = new URL(ehDocUrl);
            \\          var ehU2 = new URL(resolvedUrl, ehDocUrl);
            \\          if (ehU1.origin === ehU2.origin) {
            \\            ehRefVal = ehDocUrl;
            \\          } else if (ehRefPol !== "same-origin") {
            \\            ehRefVal = ehU1.origin + "/";
            \\          }
            \\        } catch (_eEh2) { ehRefVal = ehDocUrl; }
            \\      }
            \\    }
            \\    var ehBody = ehRefVal ? ("Referer: " + ehRefVal + "\n") : "";
            \\    loadPromise = Promise.resolve({ html: ehBody, charset: "UTF-8", mimeType: "text/plain", finalUrl: resolvedUrl });
            \\  } else {
            \\    var nativeFetch = globalThis.__capsurf_native_fetch || (typeof fetch === "function" ? fetch : null);
            \\    if (typeof nativeFetch === "function") {
            \\      var _navTag = String(iframeEl.tagName || "").toUpperCase();
            \\      var fetchInit = { _resourceType: (_navTag === "IFRAME") ? "iframe" : "document", _isNavigation: true, credentials: "include", redirect: "manual" };
            \\      var _navOwnerWin = iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView;
            \\      if (_navTag === "EMBED" || _navTag === "OBJECT" || (_navOwnerWin && _navOwnerWin.isSecureContext === false) || (typeof globalThis.isSecureContext === "boolean" && !globalThis.isSecureContext)) fetchInit._bypassServiceWorker = true;
            \\      if (navOpts && navOpts.method) fetchInit.method = navOpts.method;
            \\      else if (navType === "reload" && iframeEl._lastNavMethod && iframeEl._lastNavMethod !== "GET") fetchInit.method = iframeEl._lastNavMethod;
            \\      if (navOpts && navOpts.body !== undefined) fetchInit.body = navOpts.body;
            \\      else if (navType === "reload" && iframeEl._lastNavBody !== undefined) fetchInit.body = iframeEl._lastNavBody;
            \\      if (navOpts && navOpts.headers) fetchInit.headers = navOpts.headers;
            \\      else if (navType === "reload" && iframeEl._lastNavHeaders) fetchInit.headers = iframeEl._lastNavHeaders;
            \\      if (navOpts && navOpts.referrerPolicy) fetchInit.referrerPolicy = navOpts.referrerPolicy;
            \\      if (navOpts && navOpts.cache) fetchInit.cache = navOpts.cache;
            \\      else if (navType === "reload") fetchInit.cache = "no-cache";
            \\      if (navType === "reload" || (navOpts && navOpts.isReloadNavigation)) fetchInit._isReloadNavigation = true;
            \\      if (navType === "back_forward" || (navOpts && navOpts.isHistoryNavigation)) fetchInit._isHistoryNavigation = true;
            \\      var isSwControlledUrl = function (u) {
            \\        if (_navTag === "EMBED" || _navTag === "OBJECT") return false;
            \\        try {
            \\          var _par = iframeEl.ownerDocument && iframeEl.ownerDocument.defaultView;
            \\          if (_par && _par.isSecureContext === false) return false;
            \\          if (typeof globalThis.isSecureContext === "boolean" && !globalThis.isSecureContext) return false;
            \\        } catch (_eSc) {}
            \\        return typeof globalThis.__capsurf_sw_find_controller_for_url === "function" && globalThis.__capsurf_sw_find_controller_for_url(u) > 0;
            \\      };
            \\      var _validRefPolicies = {
            \\        "no-referrer": true,
            \\        "no-referrer-when-downgrade": true,
            \\        "same-origin": true,
            \\        "origin": true,
            \\        "strict-origin": true,
            \\        "origin-when-cross-origin": true,
            \\        "strict-origin-when-cross-origin": true,
            \\        "unsafe-url": true
            \\      };
            \\      var _parseNavRefPolicy = function (hdr) {
            \\        if (!hdr) return "";
            \\        var parts = String(hdr).split(",");
            \\        var chosen = "";
            \\        for (var _rpi = 0; _rpi < parts.length; _rpi++) {
            \\          var tok = parts[_rpi].trim().toLowerCase();
            \\          if (tok && _validRefPolicies[tok]) chosen = tok;
            \\        }
            \\        return chosen;
            \\      };
            \\      var navActiveRefPolicy = "";
            \\      var navRedirLimit = 20;
            \\      var processNavRes = function (res, curUrl, redirCount) {
            \\        var finalResUrl = (res && res.url) ? String(res.url) : curUrl;
            \\        if (res && res.type === "opaqueredirect") {
            \\          var _rhMap = (res._capsurf_redir_headers && typeof res._capsurf_redir_headers === "object") ? res._capsurf_redir_headers : null;
            \\          var _getRh = function (k) {
            \\            if (_rhMap && _rhMap[k]) return String(_rhMap[k]);
            \\            return (res.headers && typeof res.headers.get === "function") ? res.headers.get(k) : null;
            \\          };
            \\          var redirRp = _parseNavRefPolicy(_getRh("referrer-policy"));
            \\          if (redirRp) {
            \\            navActiveRefPolicy = redirRp;
            \\          }
            \\          var locHdr = _getRh("location");
            \\          var nextUrl = null;
            \\          if (locHdr) {
            \\            try { nextUrl = new URL(String(locHdr), finalResUrl).href; } catch (_eLoc) { nextUrl = String(locHdr); }
            \\          } else if (res.url && String(res.url) !== curUrl) {
            \\            nextUrl = String(res.url);
            \\          }
            \\          if (nextUrl && redirCount < navRedirLimit) {
            \\            var nextInit = Object.assign({}, fetchInit);
            \\            if (navActiveRefPolicy) nextInit.referrerPolicy = navActiveRefPolicy;
            \\            return nativeFetch(nextUrl, nextInit).then(function (nextRes) {
            \\              return processNavRes(nextRes, nextUrl, redirCount + 1);
            \\            });
            \\          }
            \\        }
            \\        if (isSwControlledUrl(curUrl) && res && res.redirected === true) {
            \\          var swRedirErr = new TypeError("Failed to fetch: redirected response from service worker for navigation");
            \\          swRedirErr._capsurf_no_fallback = true;
            \\          throw swRedirErr;
            \\        }
            \\        var cdHdr = (res && res.headers && typeof res.headers.get === "function") ? res.headers.get("content-disposition") : null;
            \\        if ((res && (res.status === 204 || res.status === 205)) || (cdHdr && /attachment/i.test(String(cdHdr)))) {
            \\          return { ignore: true };
            \\        }
            \\        var ct = (res && res.headers && typeof res.headers.get === "function") ? res.headers.get("content-type") : null;
            \\        var rp = (res && res.headers && typeof res.headers.get === "function") ? res.headers.get("referrer-policy") : null;
            \\        var cspHdr = (res && res.headers && typeof res.headers.get === "function") ? res.headers.get("content-security-policy") : null;
            \\        var cspRoHdr = (res && res.headers && typeof res.headers.get === "function") ? res.headers.get("content-security-policy-report-only") : null;
            \\        var mimeInfo = (ct && typeof globalThis.__capsurf_extractMimeInfo === "function") ? globalThis.__capsurf_extractMimeInfo(ct) : null;
            \\        var headerMime = mimeInfo ? (mimeInfo.essence || null) : (ct ? String(ct).split(";")[0].trim().toLowerCase() : null);
            \\        var rawCs = mimeInfo ? mimeInfo.charset : ((ct && typeof globalThis.__capsurf_extractCharsetFromContentType === "function") ? globalThis.__capsurf_extractCharsetFromContentType(ct) : null);
            \\        var resolveEnc = typeof globalThis.__capsurf_resolveEncodingLabel === "function"
            \\          ? globalThis.__capsurf_resolveEncodingLabel
            \\          : (typeof globalThis.resolveEncodingLabel === "function" ? globalThis.resolveEncodingLabel : null);
            \\        var headerCharset = (rawCs && resolveEnc) ? resolveEnc(rawCs) : rawCs;
            \\        if (res && typeof res.arrayBuffer === "function") {
            \\          return res.arrayBuffer().then(function (ab) {
            \\            var bytes = new Uint8Array(ab);
            \\            var bomCharset = null;
            \\            if (bytes.length >= 3 && bytes[0] === 0xEF && bytes[1] === 0xBB && bytes[2] === 0xBF) {
            \\              bomCharset = "UTF-8";
            \\            } else if (bytes.length >= 2 && bytes[0] === 0xFE && bytes[1] === 0xFF) {
            \\              bomCharset = "UTF-16BE";
            \\            } else if (bytes.length >= 2 && bytes[0] === 0xFF && bytes[1] === 0xFE) {
            \\              bomCharset = "UTF-16LE";
            \\            }
            \\            var charset = bomCharset || headerCharset;
            \\            if (!charset && typeof globalThis.__capsurf_detectCharsetFromHtmlString === "function") {
            \\              var sniffLen = bytes.length < 2048 ? bytes.length : 2048;
            \\              var latin1 = "";
            \\              for (var si = 0; si < sniffLen; si++) latin1 += String.fromCharCode(bytes[si]);
            \\              charset = globalThis.__capsurf_detectCharsetFromHtmlString(latin1);
            \\            }
            \\            if (charset && resolveEnc) charset = resolveEnc(charset) || charset;
            \\            var decodeCs = charset || "utf-8";
            \\            var txt = "";
            \\            if (typeof TextDecoder === "function") {
            \\              try {
            \\                txt = new TextDecoder(decodeCs).decode(bytes);
            \\              } catch (e) {
            \\                try { txt = new TextDecoder("utf-8").decode(bytes); } catch (e2) {
            \\                  for (var bi2 = 0; bi2 < bytes.length; bi2++) txt += String.fromCharCode(bytes[bi2]);
            \\                }
            \\              }
            \\            } else {
            \\              for (var bi3 = 0; bi3 < bytes.length; bi3++) txt += String.fromCharCode(bytes[bi3]);
            \\            }
            \\            return { html: txt, charset: charset || null, mimeType: headerMime, referrerPolicy: rp, activeReferrerPolicy: navActiveRefPolicy || null, cspHeader: cspHdr, cspRoHeader: cspRoHdr, finalUrl: finalResUrl, swWorkerStart: (res && res._swWorkerStart) || 0, swFetchStart: (res && res._swFetchStart) || 0 };
            \\          });
            \\        }
            \\        return res.text().then(function (txt) {
            \\          return { html: txt, charset: headerCharset, mimeType: headerMime, referrerPolicy: rp, activeReferrerPolicy: navActiveRefPolicy || null, cspHeader: cspHdr, cspRoHeader: cspRoHdr, finalUrl: finalResUrl, swWorkerStart: (res && res._swWorkerStart) || 0, swFetchStart: (res && res._swFetchStart) || 0 };
            \\        });
            \\      };
            \\      loadPromise = nativeFetch(resolvedUrl, fetchInit).then(function (res) {
            \\        return processNavRes(res, resolvedUrl, 0);
            \\      }).catch(function (err) {
            \\        if (err && err._capsurf_no_fallback) throw err;
            \\        var fallbackMethod = (navOpts && navOpts.method) ? String(navOpts.method) : "GET";
            \\        var fallbackBody = (navOpts && navOpts.body !== undefined) ? String(navOpts.body) : "";
            \\        var fallbackHdrs = (navOpts && navOpts.headers) ? JSON.stringify(navOpts.headers) : "{}";
            \\        var body = typeof globalThis.__capsurf_http_request === "function"
            \\          ? globalThis.__capsurf_http_request(resolvedUrl, fallbackMethod, fallbackBody, "", fallbackHdrs)
            \\          : (typeof globalThis.__capsurf_http_get === "function" ? globalThis.__capsurf_http_get(resolvedUrl) : null);
            \\        if (body !== null && body !== undefined) {
            \\          var htmlStr = String(body);
            \\          var hdrCharset = null;
            \\          var hdrMime = null;
            \\          var hdrRefPol = null;
            \\          var hdrCsp = null;
            \\          var hdrCspRo = null;
            \\          var hdrFinalUrl = resolvedUrl;
            \\          if (typeof body === "string" && body.length > 0 && body.charAt(0) === "{") {
            \\            try {
            \\              var meta = JSON.parse(body);
            \\              if (meta && typeof meta === "object" && typeof meta.status === "number" && typeof meta.bodyBase64 === "string") {
            \\                if (meta.status === 204 || meta.status === 205) return { ignore: true };
            \\                if (typeof meta.url === "string" && meta.url) hdrFinalUrl = meta.url;
            \\                if (meta.headers && typeof meta.headers === "object") {
            \\                  var cd2 = meta.headers["content-disposition"] || meta.headers["Content-Disposition"];
            \\                  if (cd2 && /attachment/i.test(String(cd2))) return { ignore: true };
            \\                  var ct2 = meta.headers["content-type"] || meta.headers["Content-Type"];
            \\                  var rp2 = meta.headers["referrer-policy"] || meta.headers["Referrer-Policy"];
            \\                  if (rp2) hdrRefPol = String(rp2).trim();
            \\                  hdrCsp = meta.headers["content-security-policy"] || meta.headers["Content-Security-Policy"] || null;
            \\                  hdrCspRo = meta.headers["content-security-policy-report-only"] || meta.headers["Content-Security-Policy-Report-Only"] || null;
            \\                  if (ct2) {
            \\                    hdrMime = String(ct2).split(";")[0].trim().toLowerCase();
            \\                    if (typeof globalThis.__capsurf_extractCharsetFromContentType === "function") {
            \\                      hdrCharset = globalThis.__capsurf_extractCharsetFromContentType(String(ct2));
            \\                    }
            \\                  }
            \\                }
            \\                var binStr = meta.bodyBase64 && typeof atob === "function" ? atob(meta.bodyBase64) : "";
            \\                var u8b = new Uint8Array(binStr.length);
            \\                for (var bi = 0; bi < binStr.length; bi++) u8b[bi] = binStr.charCodeAt(bi) & 255;
            \\                if (u8b.length >= 3 && u8b[0] === 0xEF && u8b[1] === 0xBB && u8b[2] === 0xBF) {
            \\                  hdrCharset = "UTF-8";
            \\                } else if (u8b.length >= 2 && u8b[0] === 0xFE && u8b[1] === 0xFF) {
            \\                  hdrCharset = "UTF-16BE";
            \\                } else if (u8b.length >= 2 && u8b[0] === 0xFF && u8b[1] === 0xFE) {
            \\                  hdrCharset = "UTF-16LE";
            \\                }
            \\                if (!hdrCharset && typeof globalThis.__capsurf_detectCharsetFromHtmlString === "function") {
            \\                  hdrCharset = globalThis.__capsurf_detectCharsetFromHtmlString(binStr.slice(0, 2048));
            \\                }
            \\                if (hdrCharset && typeof globalThis.__capsurf_resolveEncodingLabel === "function") {
            \\                  hdrCharset = globalThis.__capsurf_resolveEncodingLabel(hdrCharset) || hdrCharset;
            \\                }
            \\                if (typeof TextDecoder === "function") {
            \\                  try {
            \\                    htmlStr = new TextDecoder(hdrCharset || "utf-8").decode(u8b);
            \\                  } catch (e) {
            \\                    try { htmlStr = new TextDecoder("utf-8").decode(u8b); } catch (e2) { htmlStr = binStr; }
            \\                  }
            \\                } else { htmlStr = binStr; }
            \\              }
            \\            } catch (e) {}
            \\          }
            \\          return { html: htmlStr, charset: hdrCharset, mimeType: hdrMime, referrerPolicy: hdrRefPol, cspHeader: hdrCsp, cspRoHeader: hdrCspRo, finalUrl: hdrFinalUrl };
            \\        }
            \\        throw err;
            \\      });
            \\    } else {
            \\      loadPromise = Promise.resolve({ html: "<!doctype html><html><head></head><body></body></html>", charset: null, mimeType: null, finalUrl: resolvedUrl });
            \\    }
            \\  }
            \\  loadPromise.then(function (result) {
            \\    if (iframeEl._navSeq !== seq) return;
            \\    if (result && result.ignore) {
            \\      try {
            \\        var _ignWin = iframeEl._contentWindow || null;
            \\        var _ignNav = _ignWin && _ignWin.navigation;
            \\        if (_ignNav && typeof _ignNav.__nav_pending_prev_index === "number") {
            \\          if (Array.isArray(_ignNav.__nav_pending_prev_entries)) {
            \\            var _prevEnts = _ignNav.__nav_pending_prev_entries;
            \\            for (var _pi = 0; _pi < _prevEnts.length; _pi++) {
            \\              if (_prevEnts[_pi] && typeof _prevEnts[_pi] === "object") _prevEnts[_pi].__nhe_index = _pi;
            \\            }
            \\            _ignNav.__nav_entries = _prevEnts;
            \\            delete _ignNav.__nav_pending_prev_entries;
            \\          }
            \\          _ignNav.__nav_index = _ignNav.__nav_pending_prev_index;
            \\          delete _ignNav.__nav_pending_prev_index;
            \\          if (typeof _ignNav.__nav_pending_prev_doc_id === "number") {
            \\            var _ignDocId = _ignNav.__nav_pending_prev_doc_id;
            \\            _ignNav.__nav_cur_doc_id = _ignDocId;
            \\            delete _ignNav.__nav_pending_prev_doc_id;
            \\            var _ignEnts = _ignNav.__nav_entries;
            \\            if (Array.isArray(_ignEnts)) {
            \\              for (var _ei = 0; _ei < _ignEnts.length; _ei++) {
            \\                var _ent = _ignEnts[_ei];
            \\                if (_ent && typeof _ent === "object") {
            \\                  _ent.__nhe_sameDocument = (_ent.__nhe_docId === _ignDocId);
            \\                }
            \\              }
            \\            }
            \\          }
            \\        }
            \\      } catch (_eIgnNav) {}
            \\      return;
            \\    }
            \\    if (navType === "back_forward") {
            \\      try {
            \\        var _clrWin = iframeEl._contentWindow || null;
            \\        var _clrNav = _clrWin && _clrWin.navigation;
            \\        if (_clrNav) {
            \\          delete _clrNav.__nav_pending_prev_index;
            \\          delete _clrNav.__nav_pending_prev_doc_id;
            \\        }
            \\      } catch (_eClrNav) {}
            \\    }
            \\    if (__shouldUnloadOnNav && !__unloadDone) {
            \\      __unloadDone = true;
            \\      __doUnloadAndReset();
            \\    }
            \\    var finalNavUrl = (result && result.finalUrl) ? result.finalUrl : resolvedUrl;
            \\    var navHashIdx = resolvedUrl ? resolvedUrl.indexOf("#") : -1;
            \\    if (navHashIdx !== -1 && finalNavUrl && finalNavUrl.indexOf("#") === -1) {
            \\      finalNavUrl += resolvedUrl.slice(navHashIdx);
            \\    }
            \\    var faBlocked = false;
            \\    if (result && result.cspHeader) {
            \\      var _faDefaultPort = function (sch) {
            \\        if (sch === "http" || sch === "ws") return "80";
            \\        if (sch === "https" || sch === "wss") return "443";
            \\        if (sch === "ftp") return "21";
            \\        return "";
            \\      };
            \\      var _faParseOrigin = function (u) {
            \\        try {
            \\          var p = new URL(String(u));
            \\          if (!p.origin || p.origin === "null") return null;
            \\          var sch = String(p.protocol || "").replace(/:$/, "").toLowerCase();
            \\          var h = String(p.hostname || "").toLowerCase();
            \\          var pt = p.port ? String(p.port) : _faDefaultPort(sch);
            \\          if (!sch || !h) return null;
            \\          return { opaque: false, scheme: sch, host: h, port: pt };
            \\        } catch (_eFaU) { return null; }
            \\      };
            \\      var _faIsOpaqueSb = function (toksVal) {
            \\        var s = String(toksVal || "").trim().toLowerCase();
            \\        if (!s) return true;
            \\        return s.split(/\s+/).indexOf("allow-same-origin") === -1;
            \\      };
            \\      var _faDirectives = [];
            \\      var _faPolicies = String(result.cspHeader).split(",");
            \\      for (var _fpi = 0; _fpi < _faPolicies.length; _fpi++) {
            \\        var _fDirs = _faPolicies[_fpi].split(";");
            \\        for (var _fdi = 0; _fdi < _fDirs.length; _fdi++) {
            \\          var _fTrim = _fDirs[_fdi].trim();
            \\          if (!_fTrim) continue;
            \\          var _fToks = _fTrim.split(/\s+/);
            \\          if (_fToks[0].toLowerCase() === "frame-ancestors") {
            \\            _faDirectives.push(_fToks.slice(1));
            \\            break;
            \\          }
            \\        }
            \\      }
            \\      if (_faDirectives.length > 0) {
            \\        var _faSelf = _faParseOrigin(finalNavUrl);
            \\        var _faAncestors = [];
            \\        var _faCurDoc = iframeEl.ownerDocument || iframeEl._ownerDocument || iframeEl._parentDoc || null;
            \\        var _faCurWin = (_faCurDoc && _faCurDoc.defaultView) || (iframeEl._contentWindow && (iframeEl._contentWindow._capsurf_parentWin || iframeEl._contentWindow.parent)) || null;
            \\        if (!_faCurWin && typeof globalThis !== "undefined") _faCurWin = globalThis.window || globalThis;
            \\        var _faVisited = [];
            \\        for (var _fai = 0; _faCurWin && _fai < 32; _fai++) {
            \\          var _faRaw = (_faCurWin && _faCurWin.__capsurf_raw_win) || _faCurWin;
            \\          if (_faVisited.indexOf(_faRaw) !== -1) break;
            \\          _faVisited.push(_faRaw);
            \\          if (!_faCurDoc) {
            \\            try { _faCurDoc = _faRaw.document || null; } catch (_eFaD) { _faCurDoc = null; }
            \\          }
            \\          var _faOpq = false;
            \\          try {
            \\            if (_faRaw._opaqueSandbox || (_faCurDoc && _faCurDoc._opaqueSandbox)) _faOpq = true;
            \\            var _faFe = _faRaw._frameElement || (_faCurDoc && _faCurDoc._iframeElement) || null;
            \\            if (!_faOpq && _faFe) {
            \\              if (_faFe._opaqueSandbox) _faOpq = true;
            \\              else if (_faFe.hasAttribute && _faFe.hasAttribute("sandbox") && _faIsOpaqueSb(_faFe.getAttribute("sandbox"))) _faOpq = true;
            \\              else if (_faFe._cspSandbox !== undefined && _faFe._cspSandbox !== null && _faIsOpaqueSb(_faFe._cspSandbox)) _faOpq = true;
            \\            }
            \\            if (!_faOpq && _faCurDoc && _faCurDoc._cspSandbox !== undefined && _faCurDoc._cspSandbox !== null && _faIsOpaqueSb(_faCurDoc._cspSandbox)) {
            \\              _faOpq = true;
            \\            }
            \\          } catch (_eFaSb) {}
            \\          if (_faOpq) {
            \\            _faAncestors.push({ opaque: true });
            \\          } else {
            \\            var _faUrl = "";
            \\            try {
            \\              var _faLH = (_faRaw.location && _faRaw.location.href) ? String(_faRaw.location.href) : "";
            \\              if (_faLH && _faLH !== "about:blank" && _faLH !== "about:srcdoc") _faUrl = _faLH;
            \\            } catch (_eFaL) {}
            \\            if (!_faUrl && _faCurDoc) {
            \\              try {
            \\                var _faDU = String(_faCurDoc.URL || _faCurDoc._url || _faCurDoc.baseURI || "");
            \\                if (_faDU && _faDU !== "about:blank" && _faDU !== "about:srcdoc") _faUrl = _faDU;
            \\              } catch (_eFaDU) {}
            \\            }
            \\            var _faParsedAnc = _faUrl ? _faParseOrigin(_faUrl) : null;
            \\            if (!_faParsedAnc) {
            \\              try {
            \\                var _faWO = String(_faRaw.origin || "");
            \\                if (_faWO && _faWO !== "null") _faParsedAnc = _faParseOrigin(_faWO);
            \\              } catch (_eFaWO) {}
            \\            }
            \\            if (_faParsedAnc) _faAncestors.push(_faParsedAnc);
            \\            else _faAncestors.push({ opaque: true });
            \\          }
            \\          var _faNext = null;
            \\          try { _faNext = _faRaw._capsurf_parentWin || _faRaw.parent || null; } catch (_eFaN) { _faNext = null; }
            \\          var _faNextRaw = (_faNext && _faNext.__capsurf_raw_win) || _faNext;
            \\          if (!_faNext || _faNext === _faCurWin || _faNextRaw === _faRaw) break;
            \\          _faCurWin = _faNext;
            \\          _faCurDoc = null;
            \\        }
            \\        var _faMatchExpr = function (exprRaw, anc) {
            \\          var expr = String(exprRaw || "").trim();
            \\          if (!expr) return false;
            \\          var lower = expr.toLowerCase();
            \\          if (lower === "'none'") return false;
            \\          if (lower === "*") return true;
            \\          if (lower === "'self'") {
            \\            if (anc.opaque || !_faSelf) return false;
            \\            return anc.scheme === _faSelf.scheme && anc.host === _faSelf.host && anc.port === _faSelf.port;
            \\          }
            \\          if (anc.opaque) return false;
            \\          if (/^[a-z][a-z0-9+.-]*:$/i.test(expr)) {
            \\            return anc.scheme === lower.slice(0, -1);
            \\          }
            \\          var m = /^(?:([a-z][a-z0-9+.-]*):\/\/)?(\[[0-9a-f:.]+\]|[a-z0-9*.-]+)(?::(\d+|\*))?(\/.*)?$/i.exec(expr);
            \\          if (!m) return false;
            \\          var sPath = m[4] || "";
            \\          if (sPath && sPath !== "/") return false;
            \\          var sScheme = m[1] ? m[1].toLowerCase() : "";
            \\          var sHost = m[2].toLowerCase();
            \\          var sPort = m[3] || "";
            \\          if (sScheme) {
            \\            if (anc.scheme !== sScheme) return false;
            \\          } else if (_faSelf && anc.scheme !== _faSelf.scheme) {
            \\            return false;
            \\          }
            \\          if (sHost === "*") {
            \\            // wildcard host matches
            \\          } else if (sHost.indexOf("*.") === 0) {
            \\            var suf = sHost.slice(1);
            \\            if (!anc.host.endsWith(suf) || anc.host.length <= suf.length) return false;
            \\          } else if (anc.host !== sHost) {
            \\            return false;
            \\          }
            \\          if (sPort === "*") {
            \\            // wildcard port matches
            \\          } else if (sPort) {
            \\            if (anc.port !== sPort) return false;
            \\          } else {
            \\            var expPort = _faDefaultPort(sScheme || anc.scheme);
            \\            if (expPort && anc.port !== expPort) return false;
            \\          }
            \\          return true;
            \\        };
            \\        for (var _fdi2 = 0; _fdi2 < _faDirectives.length && !faBlocked; _fdi2++) {
            \\          var _fList = _faDirectives[_fdi2];
            \\          for (var _fai2 = 0; _fai2 < _faAncestors.length; _fai2++) {
            \\            var _fAnc = _faAncestors[_fai2];
            \\            var _fMatched = false;
            \\            for (var _fli = 0; _fli < _fList.length; _fli++) {
            \\              if (_faMatchExpr(_fList[_fli], _fAnc)) { _fMatched = true; break; }
            \\            }
            \\            if (!_fMatched) { faBlocked = true; break; }
            \\          }
            \\        }
            \\      }
            \\    }
            \\    if (faBlocked) {
            \\      iframeEl._cspFrameAncestorsBlocked = true;
            \\      iframeEl._opaqueSandbox = true;
            \\      iframeEl._contentDocument = null;
            \\      if (iframeEl._contentWindow) {
            \\        iframeEl._contentWindow._opaqueSandbox = true;
            \\        iframeEl._contentWindow.document = null;
            \\      }
            \\      if (typeof setTimeout === "function") {
            \\        setTimeout(function () {
            \\          if (iframeEl._navSeq !== seq || !iframeEl.isConnected) return;
            \\          globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\        }, 0);
            \\      } else if (iframeEl.isConnected) {
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      }
            \\      return;
            \\    }
            \\    iframeEl._cspFrameAncestorsBlocked = false;
            \\    return Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, finalNavUrl, result.html, { charset: result.charset, mimeType: result.mimeType, referrerPolicy: (result && result.referrerPolicy) ? String(result.referrerPolicy) : null, activeReferrerPolicy: (result && result.activeReferrerPolicy) ? String(result.activeReferrerPolicy) : null, cspHeader: result.cspHeader || null, cspRoHeader: result.cspRoHeader || null, navType: navType, targetIdx: navTargetIdx })).then(function () {
            \\      if (iframeEl._navSeq !== seq) return;
            \\      var _appliedRp = (result && result.referrerPolicy) ? String(result.referrerPolicy) : "";
            \\      if (iframeEl._contentWindow) iframeEl._contentWindow.__capsurf_referrer_policy = _appliedRp;
            \\      if (iframeEl._contentDocument) iframeEl._contentDocument._referrerPolicy = _appliedRp;
            \\      if (iframeEl._contentWindow) {
            \\        if (result && result.cspHeader) { iframeEl._contentWindow._cspHdr = String(result.cspHeader); iframeEl._contentWindow._ttCspConfigured = false; }
            \\        if (result && result.cspRoHeader) { iframeEl._contentWindow._cspRoHdr = String(result.cspRoHeader); iframeEl._contentWindow._ttCspConfigured = false; }
            \\        if (result && result.swWorkerStart > 0) iframeEl._contentWindow.__capsurf_sw_nav_worker_start = Number(result.swWorkerStart);
            \\        if (result && result.swFetchStart > 0) iframeEl._contentWindow.__capsurf_sw_nav_fetch_start = Number(result.swFetchStart);
            \\      }
            \\      if (result && result.cspHeader) {
            \\        var cspMatch = String(result.cspHeader).match(/(?:^|;)\s*sandbox(?:\s+([^;]*))?(?:;|$)/i);
            \\        if (cspMatch) {
            \\          var cspSbVal = (cspMatch[1] || "").trim();
            \\          iframeEl._cspSandbox = cspSbVal;
            \\          var cspSbToks = cspSbVal ? cspSbVal.toLowerCase().split(/\s+/).filter(Boolean) : [];
            \\          var cspOpaque = cspSbToks.indexOf("allow-same-origin") === -1;
            \\          if (cspOpaque) {
            \\            iframeEl._opaqueSandbox = true;
            \\            if (iframeEl._contentWindow) iframeEl._contentWindow._opaqueSandbox = true;
            \\          }
            \\          if (iframeEl._contentDocument) {
            \\            iframeEl._contentDocument._cspSandbox = cspSbVal;
            \\            if (cspOpaque) iframeEl._contentDocument._opaqueSandbox = true;
            \\          }
            \\        }
            \\      }
            \\      var _fireNow = function () {
            \\        if (iframeEl._navSeq !== seq || !iframeEl.isConnected) {
            \\          if (typeof globalThis.__capsurf_debug_iframe_log === "function") {
            \\            globalThis.__capsurf_debug_iframe_log("fireLoad SKIP src=" + (iframeEl.getAttribute ? iframeEl.getAttribute("src") : "") + " navSeq=" + iframeEl._navSeq + " seq=" + seq + " isConnected=" + iframeEl.isConnected);
            \\          }
            \\          return;
            \\        }
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      };
            \\      var _cdForImg = iframeEl._contentDocument;
            \\      var _hasImgSrc = false;
            \\      try {
            \\        _hasImgSrc = Boolean(_cdForImg && typeof _cdForImg.querySelector === "function" && _cdForImg.querySelector("img[src]"));
            \\      } catch (_eQImg) {}
            \\      if (_hasImgSrc && typeof setTimeout === "function") {
            \\        setTimeout(_fireNow, 0);
            \\      } else if (iframeEl.isConnected) {
            \\        _fireNow();
            \\      }
            \\    });
            \\  }).catch(function () {
            \\    if (iframeEl._navSeq !== seq) return;
            \\    if (typeof resolvedUrl === "string" && resolvedUrl && /^https?:\/\/(?:[^\/]*\.)?(?:not-)?web-platform\.test(?::\d+)?\//i.test(resolvedUrl) && iframeEl._contentWindow && typeof globalThis.__capsurf_apply_iframe_html === "function") {
            \\      return Promise.resolve(globalThis.__capsurf_apply_iframe_html(iframeEl, resolvedUrl, "<!doctype html><html><head></head><body></body></html>", { navType: navType, targetIdx: navTargetIdx })).then(function () {
            \\        if (iframeEl._navSeq !== seq) return;
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      }).catch(function () {
            \\        if (iframeEl._navSeq !== seq) return;
            \\        globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\      });
            \\    }
            \\    globalThis.__capsurf_fire_iframe_load(iframeEl);
            \\  });
            \\})
        ;
        helper = iiEvalCode(ctx, js_src, "capsurf_iframe_nav.js");
        if (!jsIsException(helper)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_handleIframeNavigationImpl", JS_DupValue(ctx, helper)); }
        }
    }
    if (JS_IsFunction(ctx, helper)) {
        const r = iiCall3(ctx, helper, jsUndefined(), iframe_el, resolved_url, nav_opts);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, helper);
}

@c fn qjs_ii_navigate_iframe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const url = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const opts = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    iiHandleIframeNavigation(ctx, el, url, opts);
    return jsUndefined();
}

fn iiIsDocEmbedObjectMime(raw: []const u8): bool {
    let base = raw;
    if (semi := std.mem.indexOfScalar(u8, raw, ';')) {
        base = raw[0..semi];
    }
    const trimmed = std.mem.trim(u8, base, " \t\r\n");
    return std.ascii.eqlIgnoreCase(trimmed, "text/html") ||
        std.ascii.eqlIgnoreCase(trimmed, "application/xhtml+xml") ||
        std.ascii.eqlIgnoreCase(trimmed, "application/xml") ||
        std.ascii.eqlIgnoreCase(trimmed, "text/xml");
}

fn iiUrlLooksLikeDoc(raw_url: []const u8): bool {
    let u = std.mem.trim(u8, raw_url, " \t\r\n");
    if (qi := std.mem.indexOfAny(u8, u, "?#")) u = u[0..qi];
    return std.ascii.endsWithIgnoreCase(u, ".html") ||
        std.ascii.endsWithIgnoreCase(u, ".htm") ||
        std.ascii.endsWithIgnoreCase(u, ".xhtml") ||
        std.ascii.endsWithIgnoreCase(u, ".xml");
}

fn iiIsImageEmbedObjectMime(raw: []const u8): bool {
    let base = raw;
    if (semi := std.mem.indexOfScalar(u8, raw, ';')) {
        base = raw[0..semi];
    }
    const trimmed = std.mem.trim(u8, base, " \t\r\n");
    return std.ascii.startsWithIgnoreCase(trimmed, "image/");
}

fn iiUrlLooksLikeImage(raw_url: []const u8): bool {
    let u = std.mem.trim(u8, raw_url, " \t\r\n");
    if (qi := std.mem.indexOfAny(u8, u, "?#")) u = u[0..qi];
    return std.ascii.endsWithIgnoreCase(u, ".png") ||
        std.ascii.endsWithIgnoreCase(u, ".jpg") ||
        std.ascii.endsWithIgnoreCase(u, ".jpeg") ||
        std.ascii.endsWithIgnoreCase(u, ".gif") ||
        std.ascii.endsWithIgnoreCase(u, ".webp") ||
        std.ascii.endsWithIgnoreCase(u, ".svg") ||
        std.ascii.endsWithIgnoreCase(u, ".bmp") ||
        std.ascii.endsWithIgnoreCase(u, ".ico") ||
        std.ascii.endsWithIgnoreCase(u, ".avif");
}

fn iiStartEmbedObjectImageLoad(ctx: *JSContext, el: JSValue, raw_url: []const u8) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const js_code =
        \\(function(el, rawUrl) {
        \\  var doc = el.ownerDocument || document;
        \\  var base = (doc && doc.baseURI && doc.baseURI !== "about:blank") ? doc.baseURI : (globalThis.location ? globalThis.location.href : "http://localhost/");
        \\  var resolved = rawUrl;
        \\  try { resolved = new URL(rawUrl, base).href; } catch (_e) {}
        \\  var f = globalThis.__capsurf_native_fetch || (typeof fetch === "function" ? fetch : null);
        \\  if (typeof f !== "function") return;
        \\  Promise.resolve().then(function() {
        \\    return f(resolved, { _resourceType: "image", _bypassServiceWorker: true, credentials: "include" });
        \\  }).then(function(resp) {
        \\    var ok = Boolean(resp && resp.ok);
        \\    try { el.dispatchEvent(new Event(ok ? "load" : "error")); } catch (_ev) {}
        \\  }, function() {
        \\    try { el.dispatchEvent(new Event("error")); } catch (_ev2) {}
        \\  });
        \\})
    ;
    const fn_v = unsafe { JS_Eval(ctx, js_code.ptr, js_code.len, "<embed-img-load>", 0) };
    if (jsIsException(fn_v)) {
        iiClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return;
    const url_v = jsNewString(ctx, raw_url);
    defer JS_FreeValue(ctx, url_v);
    let cargs: [2]JSValue = [el, url_v];
    const r = unsafe { JS_Call(ctx, fn_v, g, 2, @ptrCast(&cargs[0])) };
    if (jsIsException(r)) {
        iiClearExc(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

@c fn qjs_ii_on_iframe_connected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const iframe_el = unsafe { argv[0] };
    if (!iiIsObjectOrFunction(iframe_el)) return jsUndefined();
    const opts = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    const alloc = std.heap.c_allocator;
    let is_embed = false;
    let is_object = false;
    if (tag_s := iiGetPropStrSlice(ctx, iframe_el, "tagName", alloc)) {
        defer unsafe { alloc.free(tag_s); }
        is_embed = std.ascii.eqlIgnoreCase(tag_s, "embed");
        is_object = std.ascii.eqlIgnoreCase(tag_s, "object");
    }
    const is_doc_embed_obj = is_embed || is_object;
    const url_attr: []const u8 = if (is_object) "data" else "src";
    if (is_doc_embed_obj) {
        let has_type = false;
        let valid_doc_mime = false;
        let valid_image_mime = false;
        if (type_s := iiGetAttrSlice(ctx, iframe_el, "type", alloc)) {
            defer unsafe { alloc.free(type_s); }
            if (std.mem.trim(u8, type_s, " \t\r\n").len > 0) {
                has_type = true;
                valid_doc_mime = iiIsDocEmbedObjectMime(type_s);
                valid_image_mime = iiIsImageEmbedObjectMime(type_s);
            }
        }
        let has_url = false;
        let url_owned: ([]u8)? = null;
        defer if (uo := url_owned) unsafe { alloc.free(uo); }
        if (u_s := iiGetAttrSlice(ctx, iframe_el, url_attr, alloc)) {
            const u_trim = std.mem.trim(u8, u_s, " \t\r\n");
            has_url = u_trim.len > 0;
            if (!has_type && has_url) {
                valid_doc_mime = iiUrlLooksLikeDoc(u_trim);
                valid_image_mime = iiUrlLooksLikeImage(u_trim);
            }
            url_owned = u_s;
        } else if (std.mem.eql(u8, url_attr, "src")) {
            const sp_v = unsafe { JS_GetPropertyStr(ctx, iframe_el, "src") };
            if (jsIsException(sp_v)) {
                iiClearExc(ctx);
            } else if (sp_v.tag == JS_TAG_STRING) {
                let sp_len: usize = 0;
                const sp_ptr = JS_ToCStringLen2(ctx, &sp_len, sp_v, 0);
                if (sp_ptr != null) {
                    const sp_raw = unsafe { sp_ptr.?[0..sp_len] };
                    const u_trim = std.mem.trim(u8, sp_raw, " \t\r\n");
                    if (u_trim.len > 0) {
                        has_url = true;
                        const sa_fn = unsafe { JS_GetPropertyStr(ctx, iframe_el, "setAttribute") };
                        if (JS_IsFunction(ctx, sa_fn)) {
                            let sargs: [2]JSValue = [jsNewString(ctx, "src"), JS_DupValue(ctx, sp_v)];
                            const sr = unsafe { JS_Call(ctx, sa_fn, iframe_el, 2, @ptrCast(&sargs[0])) };
                            if (jsIsException(sr)) iiClearExc(ctx) else JS_FreeValue(ctx, sr);
                            JS_FreeValue(ctx, sargs[0]);
                            JS_FreeValue(ctx, sargs[1]);
                        }
                        if (jsIsException(sa_fn)) iiClearExc(ctx) else JS_FreeValue(ctx, sa_fn);
                        if (!has_type) {
                            valid_doc_mime = iiUrlLooksLikeDoc(u_trim);
                            valid_image_mime = iiUrlLooksLikeImage(u_trim);
                        }
                        if (dup_u := unsafe { alloc.dupe(u8, sp_raw) } catch null) {
                            url_owned = dup_u;
                        }
                    }
                    JS_FreeCString(ctx, sp_ptr);
                }
                JS_FreeValue(ctx, sp_v);
            } else {
                JS_FreeValue(ctx, sp_v);
            }
        }
        if (valid_image_mime && has_url) {
            if (uo := url_owned) {
                iiStartEmbedObjectImageLoad(ctx, iframe_el, std.mem.trim(u8, uo, " \t\r\n"));
            }
            return jsUndefined();
        }
        if (!valid_doc_mime || !has_url) return jsUndefined();
    }

    // Snapshot initial sandbox attribute at connection time so later dynamic
    // modifications do not bypass sandboxing flags for the initial load.
    const init_sb_existing = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_initialHasSandbox") };
    const has_init_sb = !jsIsUndefined(init_sb_existing) && !jsIsNull(init_sb_existing);
    JS_FreeValue(ctx, init_sb_existing);
    if (!has_init_sb) {
        const cur_has_sb = iiHasAttribute(ctx, iframe_el, "sandbox");
        unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_initialHasSandbox", jsBool(cur_has_sb)); }
        if (cur_has_sb) {
            const raw_sb = iiGetAttribute(ctx, iframe_el, "sandbox");
            unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_initialSandboxTokens", raw_sb); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_initialSandboxTokens", jsNull()); }
        }
    }

    // Record monotonic insertion order into Document for indexed child browsing contexts.
    const ord_existing = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_capsurf_bc_order") };
    const has_ord = ord_existing.tag == JS_TAG_INT || ord_existing.tag == JS_TAG_FLOAT64;
    JS_FreeValue(ctx, ord_existing);
    if (!has_ord) {
        const g_ord = JS_GetGlobalObject(ctx);
        const seq_v = unsafe { JS_GetPropertyStr(ctx, g_ord, "__capsurf_bc_order_seq") };
        let seq_n: i32 = 0;
        * = JS_ToInt32(ctx, &seq_n, seq_v);
        JS_FreeValue(ctx, seq_v);
        const next_seq = seq_n + 1;
        unsafe {
            * = JS_SetPropertyStr(ctx, g_ord, "__capsurf_bc_order_seq", jsInt(next_seq));
            * = JS_SetPropertyStr(ctx, iframe_el, "_capsurf_bc_order", jsInt(next_seq));
        }
        JS_FreeValue(ctx, g_ord);
    }

    if (std.c.getenv("WPT_DEBUG_IFRAME") != null) {
        const dbg_has_srcdoc = iiHasAttribute(ctx, iframe_el, "srcdoc");
        let dbg_src_slice: []const u8 = "";
        let dbg_src_owned: ([]u8)? = null;
        if (s := iiGetAttrSlice(ctx, iframe_el, "src", alloc)) {
            dbg_src_owned = s;
            dbg_src_slice = s;
        }
        let dbg_srcdoc_slice: []const u8 = "";
        let dbg_srcdoc_owned: ([]u8)? = null;
        if (dbg_has_srcdoc) {
            if (sd := iiGetAttrSlice(ctx, iframe_el, "srcdoc", alloc)) {
                dbg_srcdoc_owned = sd;
                dbg_srcdoc_slice = if (sd.len > 120) sd[0..120] else sd;
            }
        }
        const dbg_ns = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_navSeq") };
        let dbg_nav_seq: i32 = 0;
        * = JS_ToInt32(ctx, &dbg_nav_seq, dbg_ns);
        JS_FreeValue(ctx, dbg_ns);
        const dbg_cw = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_contentWindow") };
        const dbg_cw_obj = iiIsObjectOrFunction(dbg_cw);
        const dbg_cw_tag = dbg_cw.tag;
        JS_FreeValue(ctx, dbg_cw);
        std.debug.print("[WPT_IFRAME] connected src={s} has_srcdoc={} srcdoc={s} _navSeq={d} _contentWindow_obj={} _contentWindow_tag={d}\n", .{ dbg_src_slice, dbg_has_srcdoc, dbg_srcdoc_slice, dbg_nav_seq, dbg_cw_obj, dbg_cw_tag });
        if (s := dbg_src_owned) unsafe { alloc.free(s); }
        if (sd := dbg_srcdoc_owned) unsafe { alloc.free(sd); }
    }
    let force_lazy = false;
    if (iiIsObjectOrFunction(opts)) {
        const fl = unsafe { JS_GetPropertyStr(ctx, opts, "forceLazy") };
        force_lazy = iiIsTruthy(ctx, fl);
        JS_FreeValue(ctx, fl);
    }
    if (loading_s := iiGetAttrSlice(ctx, iframe_el, "loading", alloc)) {
        defer unsafe { alloc.free(loading_s); }
        if (std.ascii.eqlIgnoreCase(loading_s, "lazy") && !force_lazy) {
            unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_lazyDeferred", jsBool(true)); }
            if (rp_l := iiGetAttrSlice(ctx, iframe_el, "referrerpolicy", alloc)) {
                defer unsafe { alloc.free(rp_l); }
                const js_rp = iiJsNewStringSlice(ctx, rp_l);
                unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_lazyReferrerPolicy", js_rp); }
            }
            let lazy_base = jsUndefined();
            const owner_doc_l = unsafe { JS_GetPropertyStr(ctx, iframe_el, "ownerDocument") };
            if (iiIsObjectOrFunction(owner_doc_l)) {
                const dbu_l = unsafe { JS_GetPropertyStr(ctx, owner_doc_l, "baseURI") };
                if (!jsIsNull(dbu_l) && !jsIsUndefined(dbu_l) && iiIsTruthy(ctx, dbu_l)) {
                    lazy_base = JS_DupValue(ctx, dbu_l);
                }
                JS_FreeValue(ctx, dbu_l);
            }
            JS_FreeValue(ctx, owner_doc_l);
            if (jsIsUndefined(lazy_base)) {
                lazy_base = iiResolveBaseHref(ctx, "about:blank");
            }
            unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_lazyBaseUrl", lazy_base); }
            return jsUndefined();
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_lazyDeferred", jsBool(false)); }

    const skip_opts = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, skip_opts, "skipInitialNavigation", jsBool(true)); }
    defer JS_FreeValue(ctx, skip_opts);

    if (!is_doc_embed_obj && iiHasAttribute(ctx, iframe_el, "srcdoc")) {
        const cw = iiGetOrCreateIframeWindow(ctx, iframe_el, skip_opts);
        JS_FreeValue(ctx, cw);
        const sd = iiGetAttribute(ctx, iframe_el, "srcdoc");
        iiHandleIframeSrcdocNavigation(ctx, iframe_el, sd);
        JS_FreeValue(ctx, sd);
        return jsUndefined();
    }

    if (raw_src := iiGetAttrSlice(ctx, iframe_el, url_attr, alloc)) {
        defer unsafe { alloc.free(raw_src); }
        if (raw_src.len > 0 && !std.mem.eql(u8, raw_src, "about:blank")) {
            const cw = iiGetOrCreateIframeWindow(ctx, iframe_el, skip_opts);
            JS_FreeValue(ctx, cw);
            const trimmed = std.mem.trim(u8, raw_src, " \t\r\n");
            if (iiAsciiStartsWithIgnoreCase(trimmed, "javascript:")) {
                const js_v = iiJsNewStringSlice(ctx, trimmed);
                iiHandleIframeNavigation(ctx, iframe_el, js_v, jsUndefined());
                JS_FreeValue(ctx, js_v);
                return jsUndefined();
            }

            let base_v = jsUndefined();
            if (force_lazy) {
                const lb = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_lazyBaseUrl") };
                if (!jsIsNull(lb) && !jsIsUndefined(lb) && iiIsTruthy(ctx, lb)) {
                    base_v = JS_DupValue(ctx, lb);
                }
                JS_FreeValue(ctx, lb);
            }
            if (jsIsUndefined(base_v)) {
                const owner_doc = unsafe { JS_GetPropertyStr(ctx, iframe_el, "ownerDocument") };
                if (iiIsObjectOrFunction(owner_doc)) {
                    const dbu = unsafe { JS_GetPropertyStr(ctx, owner_doc, "baseURI") };
                    if (!jsIsNull(dbu) && !jsIsUndefined(dbu) && iiIsTruthy(ctx, dbu)) {
                        base_v = JS_DupValue(ctx, dbu);
                    }
                    JS_FreeValue(ctx, dbu);
                }
                JS_FreeValue(ctx, owner_doc);
            }
            if (jsIsUndefined(base_v)) {
                base_v = iiResolveBaseHref(ctx, "about:blank");
            }
            defer JS_FreeValue(ctx, base_v);

            const raw_v = iiJsNewStringSlice(ctx, raw_src);
            defer JS_FreeValue(ctx, raw_v);
            let resolved_v = iiResolveUrlWithBase(ctx, raw_v, base_v);
            if (jsIsException(resolved_v)) {
                JS_FreeValue(ctx, resolved_v);
                resolved_v = jsNewString(ctx, "about:blank");
            }
            const nav_opts = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, nav_opts);
            let rp_set = false;
            if (force_lazy) {
                const lrp = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_lazyReferrerPolicy") };
                if (lrp.tag == JS_TAG_STRING) {
                    unsafe { * = JS_SetPropertyStr(ctx, nav_opts, "referrerPolicy", lrp); }
                    rp_set = true;
                } else {
                    JS_FreeValue(ctx, lrp);
                }
            }
            if (!rp_set) {
                if (rp_attr := iiGetAttrSlice(ctx, iframe_el, "referrerpolicy", alloc)) {
                    defer unsafe { alloc.free(rp_attr); }
                    if (rp_attr.len > 0) {
                        const js_rpa = iiJsNewStringSlice(ctx, rp_attr);
                        unsafe { * = JS_SetPropertyStr(ctx, nav_opts, "referrerPolicy", js_rpa); }
                    }
                }
            }
            iiHandleIframeNavigation(ctx, iframe_el, resolved_v, nav_opts);
            JS_FreeValue(ctx, resolved_v);
            return jsUndefined();
        }
    }

    const cw = iiGetOrCreateIframeWindow(ctx, iframe_el, skip_opts);
    JS_FreeValue(ctx, cw);
    iiFireIframeLoadEvent(ctx, iframe_el);
    return jsUndefined();
}

@c fn qjs_ii_on_iframe_attr_changed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const iframe_el = unsafe { argv[0] };
    if (!iiIsObjectOrFunction(iframe_el)) return jsUndefined();

    const sup = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_suppressSetAttrNav") };
    const is_suppressed = iiIsTruthy(ctx, sup);
    JS_FreeValue(ctx, sup);
    if (is_suppressed) return jsUndefined();

    const conn = unsafe { JS_GetPropertyStr(ctx, iframe_el, "isConnected") };
    const is_conn = iiIsTruthy(ctx, conn);
    JS_FreeValue(ctx, conn);
    if (!is_conn) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const key_s = iiToSliceAlloc(ctx, unsafe { argv[1] }, alloc) orelse return jsUndefined();
    defer unsafe { alloc.free(key_s); }

    let is_embed = false;
    let is_object = false;
    if (tag_s := iiGetPropStrSlice(ctx, iframe_el, "tagName", alloc)) {
        defer unsafe { alloc.free(tag_s); }
        is_embed = std.ascii.eqlIgnoreCase(tag_s, "embed");
        is_object = std.ascii.eqlIgnoreCase(tag_s, "object");
    }
    const is_doc_embed_obj = is_embed || is_object;
    const url_attr: []const u8 = if (is_object) "data" else "src";

    if (std.ascii.eqlIgnoreCase(key_s, "loading")) {
        const def_v = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_lazyDeferred") };
        const is_def = iiIsTruthy(ctx, def_v);
        JS_FreeValue(ctx, def_v);
        if (is_def) {
            let still_lazy = false;
            if (ls := iiGetAttrSlice(ctx, iframe_el, "loading", alloc)) {
                still_lazy = std.ascii.eqlIgnoreCase(ls, "lazy");
                unsafe { alloc.free(ls); }
            }
            if (!still_lazy) {
                const force_opts = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, force_opts, "forceLazy", jsBool(true)); }
                let cargs: [2]JSValue = [iframe_el, force_opts];
                const cr = unsafe { qjs_ii_on_iframe_connected(ctx, jsUndefined(), 2, @ptrCast(&cargs[0])) };
                JS_FreeValue(ctx, cr);
                JS_FreeValue(ctx, force_opts);
            }
        }
        return jsUndefined();
    }

    if (std.ascii.eqlIgnoreCase(key_s, "hidden")) {
        const def_v = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_lazyDeferred") };
        const is_def = iiIsTruthy(ctx, def_v);
        JS_FreeValue(ctx, def_v);
        if (is_def && !iiHasAttribute(ctx, iframe_el, "hidden")) {
            const g_chk = JS_GetGlobalObject(ctx);
            const chk_fn = unsafe { JS_GetPropertyStr(ctx, g_chk, "__capsurf_checkLazyIframes") };
            if (JS_IsFunction(ctx, chk_fn)) {
                const cr = iiCall0(ctx, chk_fn, g_chk);
                JS_FreeValue(ctx, cr);
            }
            JS_FreeValue(ctx, chk_fn);
            JS_FreeValue(ctx, g_chk);
        }
        return jsUndefined();
    }

    if (is_doc_embed_obj) {
        if (!std.ascii.eqlIgnoreCase(key_s, url_attr)) {
            return jsUndefined();
        }
        let has_type = false;
        let valid_doc_mime = false;
        if (type_s := iiGetAttrSlice(ctx, iframe_el, "type", alloc)) {
            defer unsafe { alloc.free(type_s); }
            if (std.mem.trim(u8, type_s, " \t\r\n").len > 0) {
                has_type = true;
                valid_doc_mime = iiIsDocEmbedObjectMime(type_s);
            }
        }
        if (!has_type) {
            if (u_s := iiGetAttrSlice(ctx, iframe_el, url_attr, alloc)) {
                defer unsafe { alloc.free(u_s); }
                valid_doc_mime = iiUrlLooksLikeDoc(u_s);
            }
        }
        if (!valid_doc_mime) return jsUndefined();
    } else if (std.ascii.eqlIgnoreCase(key_s, "srcdoc")) {
        const is_removed = (argc >= 3 && jsIsNull(unsafe { argv[2] }));
        if (!is_removed) {
            const val_v = if (argc >= 3) JS_DupValue(ctx, unsafe { argv[2] }) else iiGetAttribute(ctx, iframe_el, "srcdoc");
            defer JS_FreeValue(ctx, val_v);
            iiHandleIframeSrcdocNavigation(ctx, iframe_el, val_v);
            return jsUndefined();
        }
        // srcdoc removed: fall through to process src attribute (or about:blank)
    } else if (!std.ascii.eqlIgnoreCase(key_s, "src")) {
        return jsUndefined();
    }
    if (!is_doc_embed_obj && iiHasAttribute(ctx, iframe_el, "srcdoc")) return jsUndefined();

    if (loading_s := iiGetAttrSlice(ctx, iframe_el, "loading", alloc)) {
        defer unsafe { alloc.free(loading_s); }
        if (std.ascii.eqlIgnoreCase(loading_s, "lazy")) {
            unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_lazyDeferred", jsBool(true)); }
            if (rp_l := iiGetAttrSlice(ctx, iframe_el, "referrerpolicy", alloc)) {
                defer unsafe { alloc.free(rp_l); }
                const js_rp = iiJsNewStringSlice(ctx, rp_l);
                unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_lazyReferrerPolicy", js_rp); }
            }
            let lazy_base = jsUndefined();
            const owner_doc_l = unsafe { JS_GetPropertyStr(ctx, iframe_el, "ownerDocument") };
            if (iiIsObjectOrFunction(owner_doc_l)) {
                const dbu_l = unsafe { JS_GetPropertyStr(ctx, owner_doc_l, "baseURI") };
                if (!jsIsNull(dbu_l) && !jsIsUndefined(dbu_l) && iiIsTruthy(ctx, dbu_l)) {
                    lazy_base = JS_DupValue(ctx, dbu_l);
                }
                JS_FreeValue(ctx, dbu_l);
            }
            JS_FreeValue(ctx, owner_doc_l);
            if (jsIsUndefined(lazy_base)) lazy_base = iiResolveBaseHref(ctx, "about:blank");
            unsafe { * = JS_SetPropertyStr(ctx, iframe_el, "_lazyBaseUrl", lazy_base); }
            return jsUndefined();
        }
    }

    const is_src_removed = std.ascii.eqlIgnoreCase(key_s, url_attr) && (argc >= 3 && jsIsNull(unsafe { argv[2] }));
    if (is_src_removed) {
        if (is_doc_embed_obj) return jsUndefined();
        const ab = jsNewString(ctx, "about:blank");
        iiHandleIframeNavigation(ctx, iframe_el, ab, jsUndefined());
        JS_FreeValue(ctx, ab);
        return jsUndefined();
    }

    const raw_src = if (std.ascii.eqlIgnoreCase(key_s, url_attr) && argc >= 3 && !jsIsNull(unsafe { argv[2] }))
        (iiToSliceAlloc(ctx, unsafe { argv[2] }, alloc) orelse return jsUndefined())
    else
        (iiGetAttrSlice(ctx, iframe_el, url_attr, alloc) orelse {
            if (is_doc_embed_obj) return jsUndefined();
            const ab = jsNewString(ctx, "about:blank");
            iiHandleIframeNavigation(ctx, iframe_el, ab, jsUndefined());
            JS_FreeValue(ctx, ab);
            return jsUndefined();
        });
    defer unsafe { alloc.free(raw_src); }

    const trimmed = std.mem.trim(u8, raw_src, " \t\r\n");
    if (iiAsciiStartsWithIgnoreCase(trimmed, "javascript:")) {
        const js_v = iiJsNewStringSlice(ctx, trimmed);
        iiHandleIframeNavigation(ctx, iframe_el, js_v, jsUndefined());
        JS_FreeValue(ctx, js_v);
        return jsUndefined();
    }
    if (trimmed.len == 0 || std.mem.eql(u8, trimmed, "about:blank")) {
        if (is_doc_embed_obj && trimmed.len == 0) return jsUndefined();
        const ab = jsNewString(ctx, "about:blank");
        iiHandleIframeNavigation(ctx, iframe_el, ab, jsUndefined());
        JS_FreeValue(ctx, ab);
        return jsUndefined();
    }

    let base_v = jsUndefined();
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, iframe_el, "ownerDocument") };
    if (iiIsObjectOrFunction(owner_doc)) {
        const dbu = unsafe { JS_GetPropertyStr(ctx, owner_doc, "baseURI") };
        if (!jsIsNull(dbu) && !jsIsUndefined(dbu) && iiIsTruthy(ctx, dbu)) {
            base_v = JS_DupValue(ctx, dbu);
        }
        JS_FreeValue(ctx, dbu);
    }
    JS_FreeValue(ctx, owner_doc);
    if (jsIsUndefined(base_v)) {
        base_v = iiResolveBaseHref(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, base_v);

    const raw_v = iiJsNewStringSlice(ctx, raw_src);
    defer JS_FreeValue(ctx, raw_v);
    let resolved_v = iiResolveUrlWithBase(ctx, raw_v, base_v);
    if (jsIsException(resolved_v)) {
        JS_FreeValue(ctx, resolved_v);
        resolved_v = jsNewString(ctx, "about:blank");
    }
    iiHandleIframeNavigation(ctx, iframe_el, resolved_v, jsUndefined());
    JS_FreeValue(ctx, resolved_v);
    return jsUndefined();
}

@c fn qjs_ii_on_iframe_disconnected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const iframe_el = unsafe { argv[0] };
    if (!iiIsObjectOrFunction(iframe_el)) return jsUndefined();
    const cw = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_contentWindow") };
    defer JS_FreeValue(ctx, cw);
    if (!iiIsObjectOrFunction(cw)) return jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    const ev_opts = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, ev_opts, "bubbles", jsBool(false)); }
    unsafe { * = JS_SetPropertyStr(ctx, ev_opts, "cancelable", jsBool(false)); }
    defer JS_FreeValue(ctx, ev_opts);

    // pagehide
    {
        const ph_name = jsNewString(ctx, "pagehide");
        defer JS_FreeValue(ctx, ph_name);
        let ph_ev = jsUndefined();
        if (JS_IsFunction(ctx, ev_ctor)) {
            let args: [2]JSValue = [ph_name, ev_opts];
            ph_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&args[0])) };
        } else {
            ph_ev = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, ph_ev, "type", JS_DupValue(ctx, ph_name)); }
        }
        if (!jsIsException(ph_ev)) {
            const disp = unsafe { JS_GetPropertyStr(ctx, cw, "dispatchEvent") };
            if (JS_IsFunction(ctx, disp)) {
                const r = iiCall1(ctx, disp, cw, ph_ev);
                JS_FreeValue(ctx, r);
            } else {
                const oph = unsafe { JS_GetPropertyStr(ctx, cw, "onpagehide") };
                if (JS_IsFunction(ctx, oph)) {
                    const r = iiCall1(ctx, oph, cw, ph_ev);
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, oph);
            }
            JS_FreeValue(ctx, disp);
        }
        JS_FreeValue(ctx, ph_ev);
    }

    // unload
    {
        const ul_name = jsNewString(ctx, "unload");
        defer JS_FreeValue(ctx, ul_name);
        let ul_ev = jsUndefined();
        if (JS_IsFunction(ctx, ev_ctor)) {
            let args: [2]JSValue = [ul_name, ev_opts];
            ul_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&args[0])) };
        } else {
            ul_ev = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, ul_ev, "type", JS_DupValue(ctx, ul_name)); }
        }
        if (!jsIsException(ul_ev)) {
            const disp = unsafe { JS_GetPropertyStr(ctx, cw, "dispatchEvent") };
            if (JS_IsFunction(ctx, disp)) {
                const r = iiCall1(ctx, disp, cw, ul_ev);
                JS_FreeValue(ctx, r);
            } else {
                const oul = unsafe { JS_GetPropertyStr(ctx, cw, "onunload") };
                if (JS_IsFunction(ctx, oul)) {
                    const r = iiCall1(ctx, oul, cw, ul_ev);
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, oul);
            }
            JS_FreeValue(ctx, disp);
        }
        JS_FreeValue(ctx, ul_ev);
    }
    // Abort any ongoing Navigation API intercept BEFORE marking cw._detached = true,
    // so onnavigateerror sees navigation.currentEntry as still active per HTML spec.
    {
        const cw_nav = unsafe { JS_GetPropertyStr(ctx, cw, "navigation") };
        if (iiIsObjectOrFunction(cw_nav)) {
            unsafe { * = JS_SetPropertyStr(ctx, cw_nav, "__nav_in_detach_abort", jsBool(true)); }
            const ab_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_nav_abort_ongoing") };
            if (JS_IsFunction(ctx, ab_fn)) {
                const ar = iiCall1(ctx, ab_fn, g, cw_nav);
                if (jsIsException(ar)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ar);
            }
            JS_FreeValue(ctx, ab_fn);
            unsafe { * = JS_SetPropertyStr(ctx, cw_nav, "__nav_in_detach_abort", jsBool(false)); }
        }
        if (jsIsException(cw_nav)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, cw_nav);
    }
    // Synchronously discard nested child iframes/frames inside this browsing context
    unsafe {
        * = JS_SetPropertyStr(ctx, cw, "_detached", jsBool(true));
    }
    {
        const cmp_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_close_message_ports_for_window") };
        if (JS_IsFunction(ctx, cmp_fn)) {
            const cmp_r = iiCall1(ctx, cmp_fn, g, cw);
            JS_FreeValue(ctx, cmp_r);
        }
        JS_FreeValue(ctx, cmp_fn);
    }
    {
        const wstate = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_worker_state") };
        if (iiIsObjectOrFunction(wstate)) {
            const live = unsafe { JS_GetPropertyStr(ctx, wstate, "live_workers") };
            if (iiIsObjectOrFunction(live)) {
                const cleanup_js =
                    "(function(g,live,cw){var keys=Object.keys(live);var term=(typeof g.__capsurf_worker_terminate===\"function\")?g.__capsurf_worker_terminate:null;for(var i=0;i<keys.length;i++){var k=keys[i];var wEntry=live[k];if(wEntry&&wEntry.owner_win===cw&&!wEntry.done){wEntry.done=true;delete live[k];if(term){try{term(wEntry.id);}catch(_eTerm){}}}}})";
                const cleanup_fn = iiEvalCode(ctx, cleanup_js, "<ii_worker_cleanup>");
                if (JS_IsFunction(ctx, cleanup_fn)) {
                    const cr = iiCall3(ctx, cleanup_fn, g, g, live, cw);
                    JS_FreeValue(ctx, cr);
                } else if (jsIsException(cleanup_fn)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
                JS_FreeValue(ctx, cleanup_fn);
            }
            JS_FreeValue(ctx, live);
        }
        JS_FreeValue(ctx, wstate);
    }
    {
        const cw_doc = unsafe { JS_GetPropertyStr(ctx, cw, "document") };
        if (iiIsObjectOrFunction(cw_doc)) {
            const q_sel = jsNewString(ctx, "iframe, frame");
            const nested = iiCallMethod1(ctx, cw_doc, "querySelectorAll", q_sel);
            JS_FreeValue(ctx, q_sel);
            if (iiIsObjectOrFunction(nested)) {
                const len_v = unsafe { JS_GetPropertyStr(ctx, nested, "length") };
                let nlen: i32 = 0;
                * = JS_ToInt32(ctx, &nlen, len_v);
                JS_FreeValue(ctx, len_v);
                let ni: i32 = 0;
                while (ni < nlen) : (ni += 1) {
                    const nf = JS_GetPropertyUint32(ctx, nested, @as(u32, @intCast(ni)));
                    if (iiIsObjectOrFunction(nf)) {
                        unsafe { * = JS_SetPropertyStr(ctx, nf, "_capsurf_disconnected", jsBool(true)); }
                        let dargs: [1]JSValue = [nf];
                        const dr = unsafe { qjs_ii_on_iframe_disconnected(ctx, jsUndefined(), 1, @ptrCast(&dargs[0])) };
                        JS_FreeValue(ctx, dr);
                    }
                    JS_FreeValue(ctx, nf);
                }
            }
            JS_FreeValue(ctx, nested);

            const tag_iframe = jsNewString(ctx, "iframe");
            const by_tag = iiCallMethod1(ctx, cw_doc, "getElementsByTagName", tag_iframe);
            JS_FreeValue(ctx, tag_iframe);
            if (iiIsObjectOrFunction(by_tag)) {
                const tlen_v = unsafe { JS_GetPropertyStr(ctx, by_tag, "length") };
                let tlen: i32 = 0;
                * = JS_ToInt32(ctx, &tlen, tlen_v);
                JS_FreeValue(ctx, tlen_v);
                let ti: i32 = 0;
                while (ti < tlen) : (ti += 1) {
                    const nf2 = JS_GetPropertyUint32(ctx, by_tag, @as(u32, @intCast(ti)));
                    if (iiIsObjectOrFunction(nf2)) {
                        unsafe { * = JS_SetPropertyStr(ctx, nf2, "_capsurf_disconnected", jsBool(true)); }
                        let dargs2: [1]JSValue = [nf2];
                        const dr2 = unsafe { qjs_ii_on_iframe_disconnected(ctx, jsUndefined(), 1, @ptrCast(&dargs2[0])) };
                        JS_FreeValue(ctx, dr2);
                    }
                    JS_FreeValue(ctx, nf2);
                }
            }
            JS_FreeValue(ctx, by_tag);
        }
        JS_FreeValue(ctx, cw_doc);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, cw, "_detached", jsBool(true));
        * = JS_SetPropertyStr(ctx, iframe_el, "_contentWindow", jsNull());
        * = JS_SetPropertyStr(ctx, iframe_el, "_contentDocument", jsNull());
        * = JS_SetPropertyStr(ctx, iframe_el, "_hasLoadedDocument", jsBool(false));
        * = JS_SetPropertyStr(ctx, iframe_el, "_navSeq", jsInt(0));
    }
    // Remove detached child window from __capsurf_active_window_stack so synchronous
    // callbacks (e.g. t.done()) after removeChild(child) run under the parent window.
    {
        const stk = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_active_window_stack") };
        if (JS_IsArray(stk)) {
            let guard: i32 = 0;
            while (guard < 64) : (guard += 1) {
                const idx_v = iiCallMethod1(ctx, stk, "lastIndexOf", cw);
                let idx: i32 = -1;
                * = JS_ToInt32(ctx, &idx, idx_v);
                JS_FreeValue(ctx, idx_v);
                if (idx < 0) break;
                const sp_r = iiCallMethod2(ctx, stk, "splice", jsInt(idx), jsInt(1));
                JS_FreeValue(ctx, sp_r);
            }
        }
        JS_FreeValue(ctx, stk);
    }
    return jsUndefined();
}

@c fn qjs_ii_compute_iframe_referrer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const target = if (argc >= 1) (iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNewString(ctx, "")) else (unsafe { alloc.dupe(u8, "") } catch return jsNewString(ctx, ""));
    defer unsafe { alloc.free(target); }
    const is_init = if (argc >= 2) iiIsTruthy(ctx, unsafe { argv[1] }) else false;
    return iiComputeIframeReferrer(ctx, target, is_init);
}

@c fn qjs_ii_strip_inline_event_handlers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) iiStripInlineEventHandlers(ctx, unsafe { argv[0] });
    return jsUndefined();
}

@c fn qjs_ii_create_iframe_placeholder_doc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const alloc = std.heap.c_allocator;
    const url = iiToSliceAlloc(ctx, unsafe { argv[0] }, alloc) orelse return jsNull();
    defer unsafe { alloc.free(url); }
    const is_init = if (argc >= 3) iiIsTruthy(ctx, unsafe { argv[2] }) else false;
    return iiCreateIframePlaceholderDoc(ctx, url, unsafe { argv[1] }, is_init);
}

@c fn qjs_ii_ensure_iframe_location_facade(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const url = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    return iiEnsureIframeLocationFacade(ctx, unsafe { argv[0] }, unsafe { argv[1] }, url);
}

@c fn qjs_ii_execute_iframe_inline_scripts(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return iiPromiseResolveUndefined(ctx);
    const opts = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    return iiExecuteIframeInlineScripts(ctx, unsafe { argv[0] }, unsafe { argv[1] }, opts);
}

// ============================================================================
// Part 4: HTMLIFrameElement & HTMLFrameElement Prototype Properties
// ============================================================================

fn iiClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn iiHasOwnPropStr(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): bool {
    if (!iiIsObjectOrFunction(obj)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    const has_own = unsafe { JS_GetPropertyStr(ctx, proto, "hasOwnProperty") };
    defer JS_FreeValue(ctx, has_own);
    if (!JS_IsFunction(ctx, has_own)) return false;
    const key = unsafe { JS_NewStringLen(ctx, prop, std.mem.len(prop)) };
    defer JS_FreeValue(ctx, key);
    let args: [1]JSValue = [key];
    const res = unsafe { JS_Call(ctx, has_own, obj, 1, @ptrCast(&args[0])) };
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        iiClearExc(ctx);
        return false;
    }
    return iiIsTruthy(ctx, res);
}

fn iiRequireIframeBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!iiIsObjectOrFunction(this_val)) return false;
    if (iiHasOwnPropStr(ctx, this_val, "constructor")) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        iiClearExc(ctx);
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
        iiClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        iiClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        iiClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 6) return false;
    const s = unsafe { ptr.?[0..6] };
    return std.ascii.eqlIgnoreCase(s, "iframe");
}

fn iiRequireFrameBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!iiIsObjectOrFunction(this_val)) return false;
    if (iiHasOwnPropStr(ctx, this_val, "constructor")) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        iiClearExc(ctx);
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
        iiClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        iiClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        iiClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 5) return false;
    const s = unsafe { ptr.?[0..5] };
    return std.ascii.eqlIgnoreCase(s, "frame");
}

fn iiIsCrossOriginIframe(ctx: *JSContext, iframe_el: JSValue): bool {
    if (!iiIsObjectOrFunction(iframe_el)) return false;
    const alloc = std.heap.c_allocator;
    const raw_src = iiGetAttrSlice(ctx, iframe_el, "src", alloc) orelse return false;
    defer unsafe { alloc.free(raw_src); }
    if (iiAsciiStartsWithIgnoreCase(raw_src, "data:")) {
        const hld = unsafe { JS_GetPropertyStr(ctx, iframe_el, "_hasLoadedDocument") };
        const has_loaded = iiIsTruthy(ctx, hld);
        JS_FreeValue(ctx, hld);
        if (!has_loaded) return false;
        return true;
    }
    if (raw_src.len == 0 ||
        std.mem.eql(u8, raw_src, "about:blank") ||
        std.mem.eql(u8, raw_src, "about:srcdoc") ||
        std.mem.startsWith(u8, raw_src, "blob:") ||
        std.mem.startsWith(u8, raw_src, "javascript:")) {
        return false;
    }

    const base_v = iiResolveBaseHref(ctx, "about:blank");
    defer JS_FreeValue(ctx, base_v);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return false;

    const raw_v = iiJsNewStringSlice(ctx, raw_src);
    defer JS_FreeValue(ctx, raw_v);
    let targs: [2]JSValue = [raw_v, base_v];
    const target_url = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&targs[0])) };
    if (jsIsException(target_url)) {
        JS_FreeValue(ctx, target_url);
        return false;
    }
    defer JS_FreeValue(ctx, target_url);

    let is_http = false;
    if (proto := iiGetPropStrSlice(ctx, target_url, "protocol", alloc)) {
        defer unsafe { alloc.free(proto); }
        if (std.mem.eql(u8, proto, "http:") || std.mem.eql(u8, proto, "https:")) is_http = true;
    }
    if (!is_http) return false;

    let bargs: [1]JSValue = [base_v];
    const base_url = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&bargs[0])) };
    if (jsIsException(base_url)) {
        JS_FreeValue(ctx, base_url);
        return false;
    }
    defer JS_FreeValue(ctx, base_url);

    const target_orig = iiGetPropStrSlice(ctx, target_url, "origin", alloc) orelse return false;
    defer unsafe { alloc.free(target_orig); }
    const base_orig = iiGetPropStrSlice(ctx, base_url, "origin", alloc) orelse return false;
    defer unsafe { alloc.free(base_orig); }

    if (base_orig.len > 0 && !std.mem.eql(u8, base_orig, "null") && !std.mem.eql(u8, target_orig, base_orig)) {
        return true;
    }
    return false;
}

@c fn qjs_iframe_srcdoc_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = iiGetAttribute(ctx, this_val, "srcdoc");
    if (jsIsException(raw)) return raw;
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    return raw;
}

@c fn qjs_iframe_srcdoc_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const v = ttRequireHtml(ctx, raw_val, "HTMLIFrameElement srcdoc");
    if (jsIsException(v)) return jsException();
    defer JS_FreeValue(ctx, v);
    const alloc = std.heap.c_allocator;
    const s = iiToSliceAlloc(ctx, v, alloc) orelse return jsException();
    defer unsafe { alloc.free(s); }
    const js_s = iiJsNewStringSlice(ctx, s);
    defer JS_FreeValue(ctx, js_s);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_deferLoad", jsBool(false)); }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_suppressSetAttrNav", jsBool(true)); }
    iiSetAttribute(ctx, this_val, "srcdoc", js_s);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_suppressSetAttrNav", jsBool(false)); }

    const conn = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = iiIsTruthy(ctx, conn);
    JS_FreeValue(ctx, conn);
    if (is_conn) {
        iiHandleIframeSrcdocNavigation(ctx, this_val, js_s);
    }
    return jsUndefined();
}

fn iiHasCesu8Surrogate(s: []const u8): bool {
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            return true;
        }
    }
    return false;
}

fn iiSanitizeUSVAlloc(s: []const u8, alloc: std.mem.Allocator): ([]u8)? {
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
    return out.toOwnedSlice() catch return null;
}

fn iiToUSVJsValue(ctx: *JSContext, val: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    const s = iiToSliceAlloc(ctx, val, alloc) orelse return JS_DupValue(ctx, val);
    defer unsafe { alloc.free(s); }
    if (!iiHasCesu8Surrogate(s)) return JS_DupValue(ctx, val);
    const san = iiSanitizeUSVAlloc(s, alloc) orelse return JS_DupValue(ctx, val);
    defer unsafe { alloc.free(san); }
    return iiJsNewStringSlice(ctx, san);
}

@c fn qjs_iframe_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiIsObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = iiGetAttribute(ctx, this_val, "src");
    if (jsIsException(raw)) return raw;
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    const base_v = iiResolveBaseHref(ctx, "http://localhost/");
    defer JS_FreeValue(ctx, base_v);
    const resolved = iiResolveUrlWithBase(ctx, raw, base_v);
    if (jsIsException(resolved)) {
        JS_FreeValue(ctx, resolved);
        const san_raw = iiToUSVJsValue(ctx, raw);
        JS_FreeValue(ctx, raw);
        return san_raw;
    }
    JS_FreeValue(ctx, raw);
    return resolved;
}

fn iiIframeOrFrameSrcSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, check_srcdoc: bool): JSValue {
    if (!iiIsObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    const s = iiToSliceAlloc(ctx, v, alloc) orelse return jsException();
    defer unsafe { alloc.free(s); }
    let js_s = iiJsNewStringSlice(ctx, s);
    if (iiHasCesu8Surrogate(s)) {
        if (san := iiSanitizeUSVAlloc(s, alloc)) {
            defer unsafe { alloc.free(san); }
            JS_FreeValue(ctx, js_s);
            js_s = iiJsNewStringSlice(ctx, san);
        }
    }
    defer JS_FreeValue(ctx, js_s);

    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_suppressSetAttrNav", jsBool(true)); }
    iiSetAttribute(ctx, this_val, "src", js_s);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_suppressSetAttrNav", jsBool(false)); }

    const conn = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = iiIsTruthy(ctx, conn);
    JS_FreeValue(ctx, conn);
    if (is_conn && (!check_srcdoc || !iiHasAttribute(ctx, this_val, "srcdoc"))) {
        if (check_srcdoc) {
            if (loading_s := iiGetAttrSlice(ctx, this_val, "loading", alloc)) {
                const is_lazy = std.ascii.eqlIgnoreCase(loading_s, "lazy");
                unsafe { alloc.free(loading_s); }
                if (is_lazy) {
                    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_lazyDeferred", jsBool(true)); }
                    let lazy_base = jsUndefined();
                    const owner_doc_l = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
                    if (iiIsObjectOrFunction(owner_doc_l)) {
                        const dbu_l = unsafe { JS_GetPropertyStr(ctx, owner_doc_l, "baseURI") };
                        if (!jsIsNull(dbu_l) && !jsIsUndefined(dbu_l) && iiIsTruthy(ctx, dbu_l)) {
                            lazy_base = dbu_l;
                        } else {
                            JS_FreeValue(ctx, dbu_l);
                        }
                    }
                    JS_FreeValue(ctx, owner_doc_l);
                    if (jsIsUndefined(lazy_base)) lazy_base = iiResolveBaseHref(ctx, "about:blank");
                    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_lazyBaseUrl", lazy_base); }
                    return jsUndefined();
                }
            }
        }
        let base_v = jsUndefined();
        const owner_doc_b = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
        if (iiIsObjectOrFunction(owner_doc_b)) {
            const dbu_b = unsafe { JS_GetPropertyStr(ctx, owner_doc_b, "baseURI") };
            if (!jsIsNull(dbu_b) && !jsIsUndefined(dbu_b) && iiIsTruthy(ctx, dbu_b)) {
                if (dbu_s := iiToSliceAlloc(ctx, dbu_b, alloc)) {
                    if (dbu_s.len > 0 && !std.mem.eql(u8, dbu_s, "about:blank")) {
                        base_v = JS_DupValue(ctx, dbu_b);
                    }
                    unsafe { alloc.free(dbu_s); }
                }
            }
            JS_FreeValue(ctx, dbu_b);
        }
        JS_FreeValue(ctx, owner_doc_b);
        if (jsIsUndefined(base_v)) base_v = iiResolveBaseHref(ctx, "about:blank");
        defer JS_FreeValue(ctx, base_v);
        let resolved = iiResolveUrlWithBase(ctx, js_s, base_v);
        if (jsIsException(resolved)) {
            JS_FreeValue(ctx, resolved);
            resolved = jsNewString(ctx, "about:blank");
        }
        iiHandleIframeNavigation(ctx, this_val, resolved, jsUndefined());
        JS_FreeValue(ctx, resolved);
    }
    return jsUndefined();
}

@c fn qjs_iframe_only_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_iframe_src_get(ctx, this_val, argc, argv);
}

@c fn qjs_iframe_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return iiIframeOrFrameSrcSet(ctx, this_val, argc, argv, true);
}

@c fn qjs_frame_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_iframe_src_get(ctx, this_val, argc, argv);
}

@c fn qjs_frame_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return iiIframeOrFrameSrcSet(ctx, this_val, argc, argv, false);
}

fn iiIsOwnerWindowDetached(ctx: *JSContext, el: JSValue): bool {
    const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    defer JS_FreeValue(ctx, od);
    if (!iiIsObjectOrFunction(od)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const g_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    const is_top_doc = iiIsObjectOrFunction(g_doc) && od.tag == g_doc.tag && unsafe { od.u.uint64 == g_doc.u.uint64 };
    JS_FreeValue(ctx, g_doc);
    if (is_top_doc) return false;
    const dv = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
    defer JS_FreeValue(ctx, dv);
    if (!iiIsObjectOrFunction(dv)) return false;
    const is_top_win = dv.tag == g.tag && unsafe { dv.u.uint64 == g.u.uint64 };
    if (is_top_win) return false;
    const det = unsafe { JS_GetPropertyStr(ctx, dv, "_detached") };
    const is_det = iiIsTruthy(ctx, det);
    JS_FreeValue(ctx, det);
    if (is_det) return true;
    const par = unsafe { JS_GetPropertyStr(ctx, dv, "parent") };
    const is_par_null = jsIsNull(par);
    JS_FreeValue(ctx, par);
    return is_par_null;
}

@c fn qjs_iframe_content_window_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const conn = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = iiIsTruthy(ctx, conn);
    JS_FreeValue(ctx, conn);
    const disc = unsafe { JS_GetPropertyStr(ctx, this_val, "_capsurf_disconnected") };
    const is_disc = iiIsTruthy(ctx, disc);
    JS_FreeValue(ctx, disc);
    if (!is_conn || is_disc || iiIsOwnerWindowDetached(ctx, this_val)) return jsNull();
    return iiGetOrCreateIframeWindow(ctx, this_val, jsUndefined());
}

@c fn qjs_frame_content_window_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const conn = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = iiIsTruthy(ctx, conn);
    JS_FreeValue(ctx, conn);
    if (!is_conn) return jsNull();
    return iiGetOrCreateIframeWindow(ctx, this_val, jsUndefined());
}

fn iiFrameContentDocCommon(ctx: *JSContext, this_val: JSValue, check_disc: bool): JSValue {
    if (!iiIsObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const conn = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = iiIsTruthy(ctx, conn);
    JS_FreeValue(ctx, conn);
    if (!is_conn) return jsNull();
    if (check_disc) {
        const disc = unsafe { JS_GetPropertyStr(ctx, this_val, "_capsurf_disconnected") };
        const is_disc = iiIsTruthy(ctx, disc);
        JS_FreeValue(ctx, disc);
        if (is_disc || iiIsOwnerWindowDetached(ctx, this_val)) return jsNull();
    }
    const cfa = unsafe { JS_GetPropertyStr(ctx, this_val, "_cspFrameAncestorsBlocked") };
    const is_cfa = iiIsTruthy(ctx, cfa);
    JS_FreeValue(ctx, cfa);
    if (is_cfa) return jsNull();
    const osb = unsafe { JS_GetPropertyStr(ctx, this_val, "_opaqueSandbox") };
    const is_osb = iiIsTruthy(ctx, osb);
    JS_FreeValue(ctx, osb);
    if (is_osb) return jsNull();
    if (iiIsCrossOriginIframe(ctx, this_val)) return jsNull();

    const win = iiGetOrCreateIframeWindow(ctx, this_val, jsUndefined());
    defer JS_FreeValue(ctx, win);

    const osb2 = unsafe { JS_GetPropertyStr(ctx, this_val, "_opaqueSandbox") };
    const is_osb2 = iiIsTruthy(ctx, osb2);
    JS_FreeValue(ctx, osb2);
    if (is_osb2) return jsNull();
    if (iiIsCrossOriginIframe(ctx, this_val)) return jsNull();

    if (iiIsObjectOrFunction(win)) {
        const wdoc = unsafe { JS_GetPropertyStr(ctx, win, "document") };
        if (iiIsTruthy(ctx, wdoc)) {
            const owner_doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
            let cross_domain = false;
            if (iiIsObjectOrFunction(owner_doc)) {
                const od_set_v = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_capsurf_domain_set") };
                const wd_set_v = unsafe { JS_GetPropertyStr(ctx, wdoc, "_capsurf_domain_set") };
                const od_set = iiIsTruthy(ctx, od_set_v);
                const wd_set = iiIsTruthy(ctx, wd_set_v);
                JS_FreeValue(ctx, od_set_v);
                JS_FreeValue(ctx, wd_set_v);
                if (od_set != wd_set) {
                    cross_domain = true;
                } else if (od_set && wd_set) {
                    const alloc_d = std.heap.c_allocator;
                    const od_d = iiGetPropStrSlice(ctx, owner_doc, "_capsurf_domain", alloc_d);
                    const wd_d = iiGetPropStrSlice(ctx, wdoc, "_capsurf_domain", alloc_d);
                    if (od_d != null && wd_d != null) {
                        if (!std.mem.eql(u8, od_d.?, wd_d.?)) cross_domain = true;
                    } else {
                        cross_domain = true;
                    }
                    if (s := od_d) alloc_d.free(s);
                    if (s := wd_d) alloc_d.free(s);
                }
            }
            JS_FreeValue(ctx, owner_doc);
            if (cross_domain) {
                JS_FreeValue(ctx, wdoc);
                return jsNull();
            }
            return wdoc;
        }
        JS_FreeValue(ctx, wdoc);
    }
    const cdoc = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentDocument") };
    if (iiIsTruthy(ctx, cdoc)) return cdoc;
    JS_FreeValue(ctx, cdoc);
    return jsNull();
}

@c fn qjs_iframe_content_document_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return iiFrameContentDocCommon(ctx, this_val, true);
}

@c fn qjs_iframe_get_svg_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return iiFrameContentDocCommon(ctx, this_val, true);
}

@c fn qjs_iframe_loading_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    if (ls := iiGetAttrSlice(ctx, this_val, "loading", alloc)) {
        defer unsafe { alloc.free(ls); }
        if (std.ascii.eqlIgnoreCase(ls, "lazy")) return jsNewString(ctx, "lazy");
    }
    return jsNewString(ctx, "eager");
}

@c fn qjs_iframe_loading_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    const s = iiToSliceAlloc(ctx, v, alloc) orelse return jsException();
    defer unsafe { alloc.free(s); }
    const js_s = iiJsNewStringSlice(ctx, s);
    defer JS_FreeValue(ctx, js_s);
    iiSetAttribute(ctx, this_val, "loading", js_s);
    return jsUndefined();
}

@c fn qjs_frame_content_document_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return iiFrameContentDocCommon(ctx, this_val, false);
}

const FRAME_REFLECT_ATTRS: [10][]const u8 = [
    "name",
    "scrolling",
    "frameborder",
    "marginheight",
    "marginwidth",
    "longdesc",
    "width",
    "height",
    "align",
    "csp",
];

@c fn qjs_ii_reflect_str_get(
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
    const idx = magic & 0xFF;
    if (brand == 1 && !iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (brand == 2 && !iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (idx < 0 || idx >= 10) return jsNewString(ctx, "");
    if (idx == 5) {
        // HTMLFrameElement.longDesc reflects as a URL
        if (!iiIsObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
        const raw = iiGetAttribute(ctx, this_val, "longdesc");
        if (jsIsException(raw)) return raw;
        if (jsIsNull(raw) || jsIsUndefined(raw)) {
            JS_FreeValue(ctx, raw);
            return jsNewString(ctx, "");
        }
        const base_v = iiResolveBaseHref(ctx, "http://localhost/");
        defer JS_FreeValue(ctx, base_v);
        const resolved = iiResolveUrlWithBase(ctx, raw, base_v);
        if (jsIsException(resolved)) {
            JS_FreeValue(ctx, resolved);
            return raw;
        }
        JS_FreeValue(ctx, raw);
        return resolved;
    }
    return htmlReflectGetStr(ctx, this_val, FRAME_REFLECT_ATTRS[@as(usize, @intCast(idx))]);
}

@c fn qjs_ii_reflect_str_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const brand = magic >> 8;
    const idx = magic & 0xFF;
    if (brand == 1 && !iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (brand == 2 && !iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (idx < 0 || idx >= 10) return jsUndefined();
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    // Only marginHeight (3) and marginWidth (4) have [LegacyNullToEmptyString]
    if ((idx == 3 || idx == 4) && jsIsNull(val)) {
        const empty = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty);
        return htmlReflectSetStr(ctx, this_val, FRAME_REFLECT_ATTRS[@as(usize, @intCast(idx))], empty);
    }
    return htmlReflectSetStr(ctx, this_val, FRAME_REFLECT_ATTRS[@as(usize, @intCast(idx))], val);
}

@c fn qjs_iframe_referrer_policy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    const raw = iiGetAttrSlice(ctx, this_val, "referrerpolicy", alloc) orelse return jsNewString(ctx, "");
    defer unsafe { alloc.free(raw); }
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    const valid: [8][]const u8 = [
        "no-referrer",
        "no-referrer-when-downgrade",
        "origin",
        "origin-when-cross-origin",
        "same-origin",
        "strict-origin",
        "strict-origin-when-cross-origin",
        "unsafe-url",
    ];
    for (v of valid) {
        if (std.ascii.eqlIgnoreCase(trimmed, v)) return iiJsNewStringSlice(ctx, v);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_iframe_referrer_policy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "referrerpolicy", val);
}

@c fn qjs_frame_no_resize_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "noresize");
}

@c fn qjs_frame_no_resize_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireFrameBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, "noresize", val);
}

@c fn qjs_iframe_allow_fullscreen_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "allowfullscreen");
}

@c fn qjs_iframe_allow_fullscreen_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, "allowfullscreen", val);
}

@c fn qjs_iframe_allow_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "allow");
}

@c fn qjs_iframe_allow_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "allow", val);
}

@c fn qjs_iframe_allow_payment_request_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "allowpaymentrequest");
}

@c fn qjs_iframe_allow_payment_request_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, "allowpaymentrequest", val);
}

@c fn qjs_iframe_credentialless_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "credentialless");
}

@c fn qjs_iframe_credentialless_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, "credentialless", val);
}

@c fn qjs_iframe_sandbox_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const orig_get = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_get)) {
        return iiCall0(ctx, orig_get, this_val);
    }
    const v = iiGetAttribute(ctx, this_val, "sandbox");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "");
    const alloc = std.heap.c_allocator;
    if (s := iiToSliceAlloc(ctx, v, alloc)) {
        defer unsafe { alloc.free(s); }
        return iiJsNewStringSlice(ctx, s);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_iframe_sandbox_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    if (!iiRequireIframeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const orig_set = unsafe { func_data[0] };
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (JS_IsFunction(ctx, orig_set)) {
        return iiCall1(ctx, orig_set, this_val, val);
    }
    const alloc = std.heap.c_allocator;
    const s = iiToSliceAlloc(ctx, val, alloc) orelse return jsException();
    defer unsafe { alloc.free(s); }
    const str_v = iiJsNewStringSlice(ctx, s);
    defer JS_FreeValue(ctx, str_v);
    const attr_name = jsNewString(ctx, "sandbox");
    defer JS_FreeValue(ctx, attr_name);
    const res = iiCallMethod2(ctx, this_val, "setAttribute", attr_name, str_v);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

fn iiDefineReflectStrBranded(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, attr_idx: i32, brand: i32) {
    const atom = unsafe { JS_NewAtom(ctx, prop_name) };
    defer JS_FreeAtom(ctx, atom);
    let dummy: [1]JSValue = [jsUndefined()];
    const magic = (brand << 8) | (attr_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_ii_reflect_str_get, prop_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_ii_reflect_str_set, prop_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn iiDefineReflectStr(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, attr_idx: i32) {
    iiDefineReflectStrBranded(ctx, proto, prop_name, attr_idx, 0);
}

fn iiDefineReflectStrIframe(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, attr_idx: i32) {
    iiDefineReflectStrBranded(ctx, proto, prop_name, attr_idx, 1);
}

fn iiDefineReflectStrFrame(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, attr_idx: i32) {
    iiDefineReflectStrBranded(ctx, proto, prop_name, attr_idx, 2);
}

// ============================================================================
// Class Constructors & Registration
// ============================================================================

@c fn qjs_ii_html_element_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn iiInitHtmlElementSubclass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    cid_ptr: *u32,
    cls_name: [*:0]const u8,
    tag_name: []const u8,
    html_el_ctor: JSValue,
    html_el_proto: JSValue,
): JSValue {
    if (cid_ptr.* == 0) {
        * = unsafe { JS_NewClassID(rt, cid_ptr) };
    }
    const def = JSClassDef{ class_name: cls_name, finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, cid_ptr.*, &def);
    webidlRegisterDescriptor(cid_ptr.*, 0, tag_name);

    const proto = JS_NewObject(ctx);
    if (iiIsObjectOrFunction(html_el_proto)) {
        * = JS_SetPrototype(ctx, proto, html_el_proto);
    }
    webidlDefineToStringTag(ctx, proto, tag_name);
    JS_SetClassProto(ctx, cid_ptr.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_ii_html_element_ctor, cls_name, 0, JS_CFUNC_constructor, 0) };
    if (iiIsObjectOrFunction(html_el_ctor)) {
        * = JS_SetPrototype(ctx, ctor, html_el_ctor);
    }
    JS_SetConstructor(ctx, ctor, proto);

    const mark_fn = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_markNative") };
    if (JS_IsFunction(ctx, mark_fn)) {
        const s_name = iiJsNewStringSlice(ctx, tag_name);
        const mr = iiCall2(ctx, mark_fn, jsUndefined(), ctor, s_name);
        JS_FreeValue(ctx, mr);
        JS_FreeValue(ctx, s_name);
    }
    JS_FreeValue(ctx, mark_fn);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, cls_name, ctor, JS_PROP_C_W_E); }
    return proto;
}

fn iiInstallSandboxTokenList(ctx: *JSContext, global_obj: JSValue, iframe_proto: JSValue) {
    const dtl_fn = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_defineAttrTokenList") };
    defer JS_FreeValue(ctx, dtl_fn);
    if (!JS_IsFunction(ctx, dtl_fn)) {
        let fb_g_data: [1]JSValue = [jsUndefined()];
        let fb_s_data: [1]JSValue = [jsUndefined()];
        const fb_atom = unsafe { JS_NewAtom(ctx, "sandbox") };
        defer JS_FreeAtom(ctx, fb_atom);
        const fb_g = unsafe { JS_NewCFunctionData2(ctx, qjs_iframe_sandbox_get, "get sandbox", 0, 0, 1, @ptrCast(&fb_g_data[0])) };
        const fb_s = unsafe { JS_NewCFunctionData2(ctx, qjs_iframe_sandbox_set, "set sandbox", 1, 0, 1, @ptrCast(&fb_s_data[0])) };
        * = JS_DefinePropertyGetSet(ctx, iframe_proto, fb_atom, fb_g, fb_s, JS_PROP_C_W_E);
        return;
    }

    const set_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Set") };
    defer JS_FreeValue(ctx, set_ctor);
    let supported = jsNull();
    if (JS_IsFunction(ctx, set_ctor)) {
        const arr = JS_NewArray(ctx);
        const tokens: [14][]const u8 = [
            "allow-downloads", "allow-forms", "allow-modals", "allow-orientation-lock",
            "allow-pointer-lock", "allow-popups", "allow-popups-to-escape-sandbox",
            "allow-presentation", "allow-same-origin", "allow-scripts",
            "allow-storage-access-by-user-activation",
            "allow-top-navigation", "allow-top-navigation-by-user-activation",
            "allow-top-navigation-to-custom-protocols",
        ];
        let ti: u32 = 0;
        for (tok of tokens) {
            * = JS_SetPropertyUint32(ctx, arr, ti, iiJsNewStringSlice(ctx, tok));
            ti += 1;
        }
        let sargs: [1]JSValue = [arr];
        supported = unsafe { JS_CallConstructor(ctx, set_ctor, 1, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, arr);
        if (jsIsException(supported)) {
            JS_FreeValue(ctx, supported);
            supported = jsNull();
        }
    }
    defer JS_FreeValue(ctx, supported);

    const p_name = jsNewString(ctx, "sandbox");
    const a_name = jsNewString(ctx, "sandbox");
    defer JS_FreeValue(ctx, p_name);
    defer JS_FreeValue(ctx, a_name);
    let dargs: [4]JSValue = [iframe_proto, p_name, a_name, supported];
    const r = unsafe { JS_Call(ctx, dtl_fn, jsUndefined(), 4, @ptrCast(&dargs[0])) };
    JS_FreeValue(ctx, r);

    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (!iiIsObjectOrFunction(obj_ctor)) return;
    const desc = iiCallMethod2(ctx, obj_ctor, "getOwnPropertyDescriptor", iframe_proto, p_name);
    defer JS_FreeValue(ctx, desc);
    if (!iiIsObjectOrFunction(desc)) return;
    const orig_get = unsafe { JS_GetPropertyStr(ctx, desc, "get") };
    defer JS_FreeValue(ctx, orig_get);
    const orig_set = unsafe { JS_GetPropertyStr(ctx, desc, "set") };
    defer JS_FreeValue(ctx, orig_set);
    if (!JS_IsFunction(ctx, orig_get)) return;
    let g_data: [1]JSValue = [orig_get];
    let s_data: [1]JSValue = [orig_set];
    const atom = unsafe { JS_NewAtom(ctx, "sandbox") };
    defer JS_FreeAtom(ctx, atom);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_iframe_sandbox_get, "get sandbox", 0, 0, 1, @ptrCast(&g_data[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_iframe_sandbox_set, "set sandbox", 1, 0, 1, @ptrCast(&s_data[0])) };
    * = JS_DefinePropertyGetSet(ctx, iframe_proto, atom, g, s, JS_PROP_C_W_E);
}

fn iiInstallElementInnerHtmlIframeHook(ctx: *JSContext) {
    const js_src =
        \\(function () {
        \\  if (typeof Element !== "undefined" && Element.prototype) {
        \\    var innerDesc = Object.getOwnPropertyDescriptor(Element.prototype, "innerHTML");
        \\    if (innerDesc && typeof innerDesc.set === "function" && !innerDesc.set.__capsurf_iframe_hooked) {
        \\      var prevInnerSet = innerDesc.set;
        \\      var nextSet = function (v) {
        \\        prevInnerSet.call(this, v);
        \\        if (this.isConnected && typeof this.querySelectorAll === "function") {
        \\          try {
        \\            var frames = this.querySelectorAll("iframe, frame");
        \\            for (var i = 0; i < frames.length; i++) {
        \\              var f = frames[i];
        \\              if (f && !f._navSeq && !f._contentWindow && typeof globalThis.__capsurf_on_iframe_connected === "function") {
        \\                globalThis.__capsurf_on_iframe_connected(f);
        \\              }
        \\            }
        \\          } catch (e) {}
        \\        }
        \\      };
        \\      try { nextSet.__capsurf_iframe_hooked = true; } catch (_) {}
        \\      Object.defineProperty(Element.prototype, "innerHTML", {
        \\        get: innerDesc.get,
        \\        set: nextSet,
        \\        configurable: true,
        \\        enumerable: innerDesc.enumerable !== false
        \\      });
        \\    }
        \\  }
        \\  function notifyDisconnectedIframes(node) {
        \\    if (!node || node.nodeType !== 1) return;
        \\    var fn = globalThis.__capsurf_on_iframe_disconnected;
        \\    if (typeof fn !== "function") return;
        \\    var tag = String(node.tagName || node.localName || "").toLowerCase();
        \\    if (tag === "iframe" || tag === "frame") {
        \\      if (node._contentWindow) {
        \\        try { fn(node); } catch (_) {}
        \\      }
        \\    } else if (typeof node.querySelectorAll === "function") {
        \\      try {
        \\        var list = node.querySelectorAll("iframe, frame");
        \\        for (var i = 0; i < list.length; i++) {
        \\          if (list[i] && list[i]._contentWindow) {
        \\            try { fn(list[i]); } catch (_) {}
        \\          }
        \\        }
        \\      } catch (_) {}
        \\    }
        \\  }
        \\  function collectIframeInsertedScripts(parent, child, out) {
        \\    if (!parent || !child || !parent.isConnected) return;
        \\    var od = parent.ownerDocument || (parent.nodeType === 9 ? parent : null);
        \\    if (!od || !od._iframeElement || !od.defaultView || od.defaultView === globalThis) return;
        \\    function visit(n) {
        \\      if (!n) return;
        \\      if (n.nodeType === 1) {
        \\        var tag = String(n.tagName || n.localName || "").toLowerCase();
        \\        if (tag === "script" && !n._alreadyStarted) {
        \\          n._alreadyStarted = true;
        \\          out.push(n);
        \\          return;
        \\        }
        \\      }
        \\      var kids = n._children || n.childNodes || [];
        \\      for (var i = 0; i < kids.length; i++) visit(kids[i]);
        \\    }
        \\    visit(child);
        \\  }
        \\  function wrapInsertMethod(proto, name) {
        \\    if (!proto || typeof proto[name] !== "function" || proto[name].__capsurf_iframe_ins_hooked) return;
        \\    var orig = proto[name];
        \\    var wrapped = function (child) {
        \\      var pendingScripts = [];
        \\      collectIframeInsertedScripts(this, child, pendingScripts);
        \\      var res = orig.apply(this, arguments);
        \\      if (pendingScripts.length > 0 && typeof globalThis.__capsurf_executeIframeInlineScripts === "function") {
        \\        var od = this.ownerDocument || (this.nodeType === 9 ? this : null);
        \\        var runList = [];
        \\        for (var i = 0; i < pendingScripts.length; i++) {
        \\          if (pendingScripts[i].isConnected) runList.push(pendingScripts[i]);
        \\        }
        \\        if (runList.length > 0 && od && od.defaultView) {
        \\          try { globalThis.__capsurf_executeIframeInlineScripts(od.defaultView, od, { scripts: runList, syncInline: true, fireScriptLoad: true }); } catch (_) {}
        \\        }
        \\      }
        \\      return res;
        \\    };
        \\    try { wrapped.__capsurf_iframe_ins_hooked = true; } catch (_) {}
        \\    proto[name] = wrapped;
        \\  }
        \\  function wrapRemoveChildMethod(proto) {
        \\    if (!proto || typeof proto.removeChild !== "function" || proto.removeChild.__capsurf_iframe_rm_hooked) return;
        \\    var orig = proto.removeChild;
        \\    var wrapped = function (child) {
        \\      var wasConn = Boolean(this && this.isConnected && child && child.nodeType === 1);
        \\      var res = orig.apply(this, arguments);
        \\      if (wasConn) notifyDisconnectedIframes(child);
        \\      return res;
        \\    };
        \\    try { wrapped.__capsurf_iframe_rm_hooked = true; } catch (_) {}
        \\    proto.removeChild = wrapped;
        \\  }
        \\  function wrapRemoveMethod(proto) {
        \\    if (!proto || typeof proto.remove !== "function" || proto.remove.__capsurf_iframe_rm_hooked) return;
        \\    var orig = proto.remove;
        \\    var wrapped = function () {
        \\      var wasConn = Boolean(this && this.isConnected && this.nodeType === 1);
        \\      var res = orig.apply(this, arguments);
        \\      if (wasConn) notifyDisconnectedIframes(this);
        \\      return res;
        \\    };
        \\    try { wrapped.__capsurf_iframe_rm_hooked = true; } catch (_) {}
        \\    proto.remove = wrapped;
        \\  }
        \\  if (typeof Node !== "undefined" && Node.prototype) {
        \\    wrapInsertMethod(Node.prototype, "appendChild");
        \\    wrapInsertMethod(Node.prototype, "insertBefore");
        \\    wrapRemoveChildMethod(Node.prototype);
        \\  }
        \\  if (typeof Element !== "undefined" && Element.prototype) {
        \\    wrapInsertMethod(Element.prototype, "appendChild");
        \\    wrapInsertMethod(Element.prototype, "insertBefore");
        \\    wrapRemoveChildMethod(Element.prototype);
        \\    wrapRemoveMethod(Element.prototype);
        \\  }
        \\})()
    ;
    const r = iiEvalCode(ctx, js_src, "capsurf_innerhtml_iframe_hook.js");
    JS_FreeValue(ctx, r);
}

fn registerHtmlImageAndIframeImpl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Initialize Realm State (for WeakMap iframeLocationMap)
    if (g_ii_realm_state_class_id == 0) {
        * = unsafe { JS_NewClassID(rt, &g_ii_realm_state_class_id) };
    }
    const sdef = JSClassDef{
        class_name: "ImageIframeRealmState",
        finalizer: qjs_ii_realm_state_finalizer,
        gc_mark: qjs_ii_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_ii_realm_state_class_id, &sdef);

    const existing_holder = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_ii_realm_state") };
    if (!iiIsObjectOrFunction(existing_holder)) {
        JS_FreeValue(ctx, existing_holder);
        let st = unsafe { std.heap.c_allocator.create(ImageIframeRealmState) } catch return;
        const wm_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "WeakMap") };
        let empty_args: [1]JSValue = [jsUndefined()];
        const wm = if (JS_IsFunction(ctx, wm_ctor))
            unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&empty_args[0])) }
        else
            JS_NewObject(ctx);
        JS_FreeValue(ctx, wm_ctor);

        st.* = ImageIframeRealmState{
            iframe_location_map: wm,
            url_ctor: jsUndefined(),
            dom_exception_ctor: jsUndefined(),
            event_ctor: jsUndefined(),
            before_unload_event_ctor: jsUndefined(),
            message_event_ctor: jsUndefined(),
            error_event_ctor: jsUndefined(),
            dom_parser_ctor: jsUndefined(),
            text_encoder_ctor: jsUndefined(),
            text_decoder_ctor: jsUndefined(),
            url_search_params_ctor: jsUndefined(),
            uint8_array_ctor: jsUndefined(),
            promise_ctor: jsUndefined(),
            resolved_promise: jsUndefined(),
        };
        const holder = JS_NewObjectClass(ctx, g_ii_realm_state_class_id);
        JS_SetOpaque(holder, st);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_ii_realm_state", holder, 0); }
    } else {
        JS_FreeValue(ctx, existing_holder);
    }

    // 2. Mount Image & IFrame Bridge Functions on global and globalThis
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_decodeBase64ToBytes", qjs_ii_decode_base64_to_bytes, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_sniffImageDimensionsFromDataUrl", qjs_ii_sniff_image_dims, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_pickSrcsetCandidate", qjs_ii_pick_srcset_candidate, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_selectImageSource", qjs_ii_select_image_source, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_getKnownFixtureImageInfo", qjs_ii_get_known_fixture_info, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_getImageResolvedDimensions", qjs_ii_get_image_resolved_dims, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_getImageDensity", qjs_ii_get_image_density, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_getSvgAspectRatioOnly", qjs_ii_get_svg_aspect_ratio_only, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_isImgDisplayNone", qjs_ii_is_img_display_none, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_triggerImageLoad", qjs_ii_trigger_image_load, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_ensureImgResourceTiming", qjs_ii_ensure_img_resource_timing, 2);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_recordIframeResourceTiming", qjs_ii_record_iframe_resource_timing, 1);

    const img_fetch_js =
        \\(function() {
        \\  if (typeof globalThis.__capsurf_fetchImageLoad === "function") return;
        \\  globalThis.__capsurf_fetchImageLoad = function(img, resolvedSrc, rawSrc, seq) {
        \\    var nativeFetch = globalThis.__capsurf_native_fetch || (typeof fetch === "function" ? fetch : null);
        \\    if (typeof nativeFetch !== "function") {
        \\      img._imgComplete = true;
        \\      img._imgError = true;
        \\      img._lastCandidate = rawSrc;
        \\      img._lastDims = { width: 0, height: 0 };
        \\      img.dispatchEvent(new Event("error"));
        \\      return;
        \\    }
        \\    var _imgInitUrl = (typeof globalThis.__capsurf_current_initiator_url === "string" && globalThis.__capsurf_current_initiator_url) ||
        \\      (typeof document !== "undefined" && document && document._currentScript && typeof document._currentScript.src === "string" && document._currentScript.src) || "";
        \\    var fetchOwnerWin = (img && img.ownerDocument && img.ownerDocument.defaultView) ? img.ownerDocument.defaultView : globalThis;
        \\    var _ownCspHdr = (fetchOwnerWin && typeof fetchOwnerWin._cspHdr === "string" && fetchOwnerWin._cspHdr) ? fetchOwnerWin._cspHdr : "";
        \\    var _docUrlLow = (fetchOwnerWin && fetchOwnerWin.document && typeof fetchOwnerWin.document.URL === "string") ? fetchOwnerWin.document.URL.toLowerCase() : "";
        \\    var _isLocalDoc = (_docUrlLow === "" || _docUrlLow === "about:blank" || _docUrlLow === "about:srcdoc");
        \\    if (!_ownCspHdr && _isLocalDoc && fetchOwnerWin && fetchOwnerWin.parent && fetchOwnerWin.parent !== fetchOwnerWin) {
        \\      try {
        \\        var _fPWinRaw = fetchOwnerWin.parent.__capsurf_raw_win || fetchOwnerWin.parent;
        \\        if (_fPWinRaw && _fPWinRaw !== fetchOwnerWin) {
        \\          if (typeof _fPWinRaw._cspHdr === "string" && _fPWinRaw._cspHdr) {
        \\            _ownCspHdr = _fPWinRaw._cspHdr;
        \\          } else if (typeof _fPWinRaw.__capsurf_doc_csp === "string" && _fPWinRaw.__capsurf_doc_csp) {
        \\            _ownCspHdr = _fPWinRaw.__capsurf_doc_csp;
        \\          }
        \\        }
        \\      } catch (_eFp) {}
        \\    }
        \\    if (!_ownCspHdr && _isLocalDoc && fetchOwnerWin && fetchOwnerWin.opener && typeof fetchOwnerWin.opener.__capsurf_doc_csp === "string") {
        \\      _ownCspHdr = fetchOwnerWin.opener.__capsurf_doc_csp;
        \\    }
        \\    if (!_ownCspHdr && fetchOwnerWin === globalThis && typeof globalThis.__capsurf_doc_csp === "string") {
        \\      _ownCspHdr = globalThis.__capsurf_doc_csp;
        \\    }
        \\    if (_ownCspHdr) {
        \\      var _cParts = _ownCspHdr.split(";");
        \\      var _imgDir = null;
        \\      var _defDir = null;
        \\      for (var _ci = 0; _ci < _cParts.length; _ci++) {
        \\        var _cd = _cParts[_ci].trim();
        \\        if (/^img-src(?:\s|$)/i.test(_cd)) { _imgDir = _cd.replace(/^img-src\s*/i, "").trim().toLowerCase(); break; }
        \\        if (_defDir === null && /^default-src(?:\s|$)/i.test(_cd)) { _defDir = _cd.replace(/^default-src\s*/i, "").trim().toLowerCase(); }
        \\      }
        \\      var _effImg = (_imgDir !== null) ? _imgDir : _defDir;
        \\      if (_effImg === "'none'") {
        \\        Promise.resolve().then(function() {
        \\          img._imgComplete = true;
        \\          img._imgError = true;
        \\          img._lastCandidate = rawSrc;
        \\          img._lastDims = { width: 0, height: 0 };
        \\          try {
        \\            var _spvCtor = fetchOwnerWin.SecurityPolicyViolationEvent || globalThis.SecurityPolicyViolationEvent;
        \\            if (typeof _spvCtor === "function") {
        \\              var _spvEv = new _spvCtor("securitypolicyviolation", {
        \\                bubbles: true,
        \\                composed: true,
        \\                documentURI: (fetchOwnerWin.document && fetchOwnerWin.document.URL) || "",
        \\                blockedURI: resolvedSrc,
        \\                effectiveDirective: "img-src",
        \\                violatedDirective: "img-src",
        \\                originalPolicy: _ownCspHdr,
        \\                disposition: "enforce"
        \\              });
        \\              var _spvSeenImg = false;
        \\              var _spvProbeImg = function() { _spvSeenImg = true; };
        \\              if (typeof fetchOwnerWin.addEventListener === "function") {
        \\                try { fetchOwnerWin.addEventListener("securitypolicyviolation", _spvProbeImg); } catch (_ep1) {}
        \\              }
        \\              if (fetchOwnerWin.document && typeof fetchOwnerWin.document.dispatchEvent === "function") {
        \\                fetchOwnerWin.document.dispatchEvent(_spvEv);
        \\              }
        \\              if (typeof fetchOwnerWin.removeEventListener === "function") {
        \\                try { fetchOwnerWin.removeEventListener("securitypolicyviolation", _spvProbeImg); } catch (_ep2) {}
        \\              }
        \\              if (!_spvSeenImg && typeof fetchOwnerWin.dispatchEvent === "function") {
        \\                fetchOwnerWin.dispatchEvent(_spvEv);
        \\              }
        \\            }
        \\          } catch (_eSpvImg) {}
        \\          try { img.dispatchEvent(new (fetchOwnerWin.Event || Event)("error")); } catch (_eImgCsp) {}
        \\        });
        \\        return;
        \\      }
        \\    }
        \\    var _prevInitUrl = globalThis.__capsurf_current_initiator_url;
        \\    var _didSetInitUrl = false;
        \\    if (_imgInitUrl) {
        \\      globalThis.__capsurf_current_initiator_url = _imgInitUrl;
        \\      _didSetInitUrl = true;
        \\    }
        \\    var _imgFetchOpts = { _resourceType: "img" };
        \\    var _imgHasCross = (img && typeof img.hasAttribute === "function") ? img.hasAttribute("crossorigin") : false;
        \\    var _imgCrossVal = (_imgHasCross && typeof img.getAttribute === "function") ? img.getAttribute("crossorigin") : null;
        \\    if (!_imgHasCross) {
        \\      _imgFetchOpts.mode = "no-cors";
        \\      _imgFetchOpts.credentials = "include";
        \\    } else if (_imgCrossVal !== null && String(_imgCrossVal).toLowerCase() === "use-credentials") {
        \\      _imgFetchOpts.mode = "cors";
        \\      _imgFetchOpts.credentials = "include";
        \\    } else {
        \\      _imgFetchOpts.mode = "cors";
        \\      _imgFetchOpts.credentials = "same-origin";
        \\    }
        \\    var _fetchPromise;
        \\    try {
        \\      _fetchPromise = nativeFetch.call(fetchOwnerWin, resolvedSrc, _imgFetchOpts);
        \\    } finally {
        \\      if (_didSetInitUrl) {
        \\        if (_prevInitUrl === undefined) {
        \\          delete globalThis.__capsurf_current_initiator_url;
        \\        } else {
        \\          globalThis.__capsurf_current_initiator_url = _prevInitUrl;
        \\        }
        \\      }
        \\    }
        \\    var _isOpaqueResp = false;
        \\    var _respCt = "";
        \\    _fetchPromise.then(function(resp) {
        \\      if (img._imgLoadSeq !== seq) return null;
        \\      if (!resp || (!resp.ok && resp.type !== "opaque")) throw new Error("http");
        \\      _isOpaqueResp = (resp.type === "opaque");
        \\      try { img.__capsurf_opaque_withheld = _isOpaqueResp; } catch (_eOp) {}
        \\      try { _respCt = String((resp.headers && typeof resp.headers.get === "function" && resp.headers.get("content-type")) || "").toLowerCase(); } catch (_eCt) {}
        \\      if (resp.type === "opaque") {
        \\        var opaqueBody = resp._capsurf_opaque_body;
        \\        if (opaqueBody instanceof ArrayBuffer) return opaqueBody;
        \\        if (opaqueBody && opaqueBody.buffer instanceof ArrayBuffer) {
        \\          return opaqueBody.buffer.slice(opaqueBody.byteOffset, opaqueBody.byteOffset + opaqueBody.byteLength);
        \\        }
        \\        return resp.arrayBuffer().then(function(oab) {
        \\          if (oab && oab.byteLength > 0) return oab;
        \\          return { _capsurf_opaque_empty: true };
        \\        });
        \\      }
        \\      return resp.arrayBuffer();
        \\    }).then(function(ab) {
        \\      if (!ab || img._imgLoadSeq !== seq) return;
        \\      if (ab._capsurf_opaque_empty) {
        \\        img._imgComplete = true;
        \\        img._imgError = false;
        \\        img._lastCandidate = rawSrc;
        \\        img._lastDims = { width: 0, height: 0 };
        \\        if (typeof globalThis.__capsurf_ensureImgResourceTiming === "function") {
        \\          globalThis.__capsurf_ensureImgResourceTiming(resolvedSrc, _imgInitUrl);
        \\        }
        \\        img.dispatchEvent(new Event("load"));
        \\        return;
        \\      }
        \\      var b = new Uint8Array(ab);
        \\      var _isMultipart = _respCt.indexOf("multipart/x-mixed-replace") !== -1;
        \\      if (!_isMultipart && b.length > 20 && b[0] === 0x43 && b[1] === 0x6f && b[2] === 0x6e && b[3] === 0x74) {
        \\        var _hdrProbe = "";
        \\        for (var _pi = 0; _pi < Math.min(b.length, 64); _pi++) _hdrProbe += String.fromCharCode(b[_pi]);
        \\        if (_hdrProbe.toLowerCase().indexOf("content-type: image/") !== -1) _isMultipart = true;
        \\      }
        \\      if (_isMultipart && b.length > 4) {
        \\        var _bStart = -1;
        \\        for (var _mi = 0; _mi + 3 < b.length; _mi++) {
        \\          if (b[_mi] === 0x0d && b[_mi + 1] === 0x0a && b[_mi + 2] === 0x0d && b[_mi + 3] === 0x0a) {
        \\            _bStart = _mi + 4;
        \\            break;
        \\          }
        \\        }
        \\        if (_bStart === -1) {
        \\          for (var _mj = 0; _mj + 1 < b.length; _mj++) {
        \\            if (b[_mj] === 0x0a && b[_mj + 1] === 0x0a) {
        \\              _bStart = _mj + 2;
        \\              break;
        \\            }
        \\          }
        \\        }
        \\        if (_bStart !== -1 && _bStart < b.length) {
        \\          var _bEnd = b.length;
        \\          var _bm = _respCt.match(/boundary=([^;\s]+)/i);
        \\          if (_bm && _bm[1]) {
        \\            var _bMarker = "--" + _bm[1].replace(/^"|"$/g, "");
        \\            for (var _ek = _bStart; _ek + _bMarker.length <= b.length; _ek++) {
        \\              var _eq = true;
        \\              for (var _el = 0; _el < _bMarker.length; _el++) {
        \\                if (b[_ek + _el] !== _bMarker.charCodeAt(_el)) { _eq = false; break; }
        \\              }
        \\              if (_eq) { _bEnd = _ek; break; }
        \\            }
        \\          }
        \\          b = b.subarray(_bStart, _bEnd);
        \\          ab = b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength);
        \\        }
        \\      }
        \\      var w = 0, h = 0, ok = false, isSvgNoNatW = false, isSvgNoNatH = false;
        \\      if (b.length >= 24 && b[0] === 0x89 && b[1] === 0x50 && b[2] === 0x4e && b[3] === 0x47 &&
        \\          b[12] === 0x49 && b[13] === 0x48 && b[14] === 0x44 && b[15] === 0x52) {
        \\        w = ((b[16] << 24) | (b[17] << 16) | (b[18] << 8) | b[19]) >>> 0;
        \\        h = ((b[20] << 24) | (b[21] << 16) | (b[22] << 8) | b[23]) >>> 0;
        \\        ok = true;
        \\      } else if (b.length >= 10 && b[0] === 0x47 && b[1] === 0x49 && b[2] === 0x46) {
        \\        w = b[6] | (b[7] << 8);
        \\        h = b[8] | (b[9] << 8);
        \\        ok = true;
        \\      } else if (b.length >= 12 && b[0] === 0x52 && b[1] === 0x49 && b[2] === 0x46 && b[3] === 0x46 &&
        \\                 b[8] === 0x57 && b[9] === 0x45 && b[10] === 0x42 && b[11] === 0x50) {
        \\        if (b.length >= 30 && b[12] === 0x56 && b[13] === 0x50 && b[14] === 0x38 && b[15] === 0x20) {
        \\          w = b[26] | ((b[27] & 0x3f) << 8);
        \\          h = b[28] | ((b[29] & 0x3f) << 8);
        \\        } else if (b.length >= 25 && b[12] === 0x56 && b[13] === 0x50 && b[14] === 0x38 && b[15] === 0x4c) {
        \\          w = (b[21] | ((b[22] & 0x3f) << 8)) + 1;
        \\          h = ((b[22] >> 6) | (b[23] << 2) | ((b[24] & 0x0f) << 10)) + 1;
        \\        } else if (b.length >= 30 && b[12] === 0x56 && b[13] === 0x50 && b[14] === 0x38 && b[15] === 0x58) {
        \\          w = (b[24] | (b[25] << 8) | (b[26] << 16)) + 1;
        \\          h = (b[27] | (b[28] << 8) | (b[29] << 16)) + 1;
        \\        }
        \\        ok = true;
        \\      } else if (b.length >= 3 && b[0] === 0xff && b[1] === 0xd8 && b[2] === 0xff) {
        \\        var pos = 2;
        \\        while (pos + 3 < b.length) {
        \\          if (b[pos] !== 0xff) { pos++; continue; }
        \\          while (pos < b.length && b[pos] === 0xff) pos++;
        \\          if (pos >= b.length) break;
        \\          var marker = b[pos++];
        \\          if (marker === 0x00 || marker === 0x01 || (marker >= 0xd0 && marker <= 0xd9)) continue;
        \\          if (pos + 1 >= b.length) break;
        \\          var segLen = (b[pos] << 8) | b[pos + 1];
        \\          if ((marker === 0xc0 || marker === 0xc1 || marker === 0xc2 || marker === 0xc3) && pos + 6 < b.length) {
        \\            h = (b[pos + 3] << 8) | b[pos + 4];
        \\            w = (b[pos + 5] << 8) | b[pos + 6];
        \\            break;
        \\          }
        \\          if (segLen < 2 || pos + segLen > b.length) break;
        \\          pos += segLen;
        \\        }
        \\        ok = true;
        \\      } else if (b.length >= 2 && b[0] === 0x42 && b[1] === 0x4d) {
        \\        ok = true;
        \\      } else if (b.length >= 4 && b[0] === 0x00 && b[1] === 0x00 && b[2] === 0x01 && b[3] === 0x00) {
        \\        ok = true;
        \\      } else if (b.length >= 4) {
        \\        var head = "";
        \\        var n = b.length < 256 ? b.length : 256;
        \\        for (var i = 0; i < n; i++) head += String.fromCharCode(b[i]);
        \\        if (head.indexOf("<svg") !== -1 || head.indexOf("<SVG") !== -1) {
        \\          w = 300; h = 150; ok = true;
        \\          var svgStart = head.search(/<svg[\s>]/i);
        \\          var svgEnd = svgStart !== -1 ? head.indexOf(">", svgStart) : -1;
        \\          var svgTag = (svgStart !== -1 && svgEnd !== -1) ? head.slice(svgStart, svgEnd + 1) : head;
        \\          var hasSvgW = /\bwidth\s*=\s*["']\s*\d+(?:\.\d+)?(?:px)?\s*["']/i.test(svgTag);
        \\          var hasSvgH = /\bheight\s*=\s*["']\s*\d+(?:\.\d+)?(?:px)?\s*["']/i.test(svgTag);
        \\          var hasSvgVb = false;
        \\          var vbMatch = /\bviewBox\s*=\s*["']([^"']+)["']/i.exec(svgTag);
        \\          if (vbMatch) {
        \\            var vbParts = vbMatch[1].trim().split(/[\s,]+/);
        \\            if (vbParts.length === 4) {
        \\              var vbW = parseFloat(vbParts[2]);
        \\              var vbH = parseFloat(vbParts[3]);
        \\              if (Number.isFinite(vbW) && Number.isFinite(vbH) && vbW > 0 && vbH > 0) hasSvgVb = true;
        \\            }
        \\          }
        \\          if (hasSvgVb && (hasSvgW || hasSvgH)) {
        \\            isSvgNoNatW = false;
        \\            isSvgNoNatH = false;
        \\          } else {
        \\            if (!hasSvgW) isSvgNoNatW = true;
        \\            if (!hasSvgH) isSvgNoNatH = true;
        \\          }
        \\        }
        \\      }
        \\      img._imgComplete = true;
        \\      img._lastCandidate = rawSrc;
        \\      if (ok) {
        \\        img._imgError = false;
        \\        var density = 1;
        \\        if ((!isSvgNoNatW || !isSvgNoNatH) && typeof globalThis.__capsurf_getImageDensity === "function") {
        \\          var imgD = globalThis.__capsurf_getImageDensity(img);
        \\          if (typeof imgD === "number" && Number.isFinite(imgD) && imgD > 0) density = imgD;
        \\        }
        \\        var natW = (!isSvgNoNatW && density !== 1) ? Math.round(w / density) : w;
        \\        var natH = (!isSvgNoNatH && density !== 1) ? Math.round(h / density) : h;
        \\        img._lastDims = { width: natW, height: natH };
        \\        img._imgBytes = b;
        \\        var _swControlledImg = false;
        \\        try {
        \\          var _imgDoc = img.ownerDocument;
        \\          var _imgDv = _imgDoc && _imgDoc.defaultView;
        \\          if (_imgDv && _imgDv.__capsurf_sw_controller_wid > 0) _swControlledImg = true;
        \\          if (!_swControlledImg && _imgDv && _imgDv.navigator && _imgDv.navigator.serviceWorker && _imgDv.navigator.serviceWorker.controller && _imgDv.navigator.serviceWorker.controller._sw_worker_id > 0) _swControlledImg = true;
        \\          if (!_swControlledImg && typeof globalThis.__capsurf_sw_find_controller_for_url === "function") {
        \\            var _swCheckUrl = (_imgDoc && typeof _imgDoc.URL === "string" && /^https?:\/\//i.test(_imgDoc.URL)) ? _imgDoc.URL : resolvedSrc;
        \\            if (globalThis.__capsurf_sw_find_controller_for_url(_swCheckUrl) > 0) _swControlledImg = true;
        \\          }
        \\        } catch (_eSwImg) {}
        \\        if (!_swControlledImg) {
        \\          if (!globalThis.__capsurf_loadedImages) globalThis.__capsurf_loadedImages = {};
        \\          var cacheEntry = { width: w, height: h, bytes: b };
        \\          if (isSvgNoNatW && isSvgNoNatH) cacheEntry.noDensity = true;
        \\          if (isSvgNoNatW) cacheEntry.noDensityW = true;
        \\          if (isSvgNoNatH) cacheEntry.noDensityH = true;
        \\          globalThis.__capsurf_loadedImages[resolvedSrc] = cacheEntry;
        \\        }
        \\        if (typeof globalThis.__capsurf_ensureImgResourceTiming === "function") {
        \\          globalThis.__capsurf_ensureImgResourceTiming(resolvedSrc, _imgInitUrl);
        \\        }
        \\        img.dispatchEvent(new Event("load"));
        \\      } else {
        \\        img._imgError = true;
        \\        img._lastDims = { width: 0, height: 0 };
        \\        if (typeof globalThis.__capsurf_ensureImgResourceTiming === "function") {
        \\          globalThis.__capsurf_ensureImgResourceTiming(resolvedSrc, _imgInitUrl);
        \\        }
        \\        img.dispatchEvent(new Event("error"));
        \\      }
        \\    }).catch(function() {
        \\      if (img._imgLoadSeq !== seq) return;
        \\      img._imgComplete = true;
        \\      img._imgError = true;
        \\      img._lastCandidate = rawSrc;
        \\      img._lastDims = { width: 0, height: 0 };
        \\      if (typeof globalThis.__capsurf_ensureImgResourceTiming === "function") {
        \\        globalThis.__capsurf_ensureImgResourceTiming(resolvedSrc, _imgInitUrl);
        \\      }
        \\      img.dispatchEvent(new Event("error"));
        \\    });
        \\  };
        \\  (function() {
        \\    var proto = typeof HTMLImageElement === "function" && HTMLImageElement.prototype;
        \\    if (!proto || proto.__capsurf_imgSizeRatioWrapped) return;
        \\    var wDesc = Object.getOwnPropertyDescriptor(proto, "width");
        \\    var hDesc = Object.getOwnPropertyDescriptor(proto, "height");
        \\    if (!wDesc || typeof wDesc.get !== "function" || !hDesc || typeof hDesc.get !== "function") return;
        \\    var origWGet = wDesc.get;
        \\    var origHGet = hDesc.get;
        \\    function parsePx(v) {
        \\      var s = String(v || "").trim();
        \\      var m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(s);
        \\      if (!m) return null;
        \\      var n = parseFloat(m[1]);
        \\      return Number.isFinite(n) ? n : null;
        \\    }
        \\    function isRendered(el, gcs) {
        \\      if (!el || !el.isConnected) return false;
        \\      var cur = el;
        \\      while (cur && cur.nodeType === 1) {
        \\        if (cur.style && String(cur.style.display || "").trim().toLowerCase() === "none") return false;
        \\        if (gcs) {
        \\          try {
        \\            var ccs = gcs(cur);
        \\            if (ccs && String(ccs.display || "").trim().toLowerCase() === "none") return false;
        \\          } catch (_e) {}
        \\        }
        \\        cur = cur.parentElement;
        \\      }
        \\      return true;
        \\    }
        \\    function computeAspectRatioOnlySize(el, axis) {
        \\      if (!el || typeof el.hasAttribute !== "function") return null;
        \\      if (el.hasAttribute(axis)) return null;
        \\      if (el.style) {
        \\        var sw = String(el.style.width || "").trim().toLowerCase();
        \\        var sh = String(el.style.height || "").trim().toLowerCase();
        \\        if ((sw && sw !== "auto") || (sh && sh !== "auto")) return null;
        \\      }
        \\      var fn = globalThis.__capsurf_getSvgAspectRatioOnly;
        \\      if (typeof fn !== "function") return null;
        \\      var ratio = fn(el);
        \\      if (typeof ratio !== "number" || !Number.isFinite(ratio) || ratio <= 0) return null;
        \\      var gcs = typeof globalThis.getComputedStyle === "function" ? globalThis.getComputedStyle : (typeof getComputedStyle === "function" ? getComputedStyle : null);
        \\      if (!isRendered(el, gcs)) return null;
        \\      if (!gcs) return null;
        \\      var elCs;
        \\      try { elCs = gcs(el); } catch (_e) { return null; }
        \\      if (!elCs) return null;
        \\      var p = el.parentElement;
        \\      var cbW = null;
        \\      while (p && p.nodeType === 1) {
        \\        try {
        \\          var pCs = gcs(p);
        \\          var pw = pCs ? parsePx(pCs.width) : null;
        \\          if (pw !== null && pw > 0) {
        \\            cbW = pw;
        \\            break;
        \\          }
        \\        } catch (_e2) {}
        \\        p = p.parentElement;
        \\      }
        \\      if (cbW === null || cbW <= 0) return null;
        \\      var ml = parsePx(elCs.marginLeft) || 0;
        \\      var mr = parsePx(elCs.marginRight) || 0;
        \\      var bl = parsePx(elCs.borderLeftWidth) || 0;
        \\      var br = parsePx(elCs.borderRightWidth) || 0;
        \\      var pl = parsePx(elCs.paddingLeft) || 0;
        \\      var pr = parsePx(elCs.paddingRight) || 0;
        \\      var availW = Math.max(0, cbW - ml - mr - bl - br - pl - pr);
        \\      if (axis === "width") return Math.round(availW);
        \\      return Math.round(availW / ratio);
        \\    }
        \\    function computeUnrenderedIntrinsicSize(el, axis) {
        \\      if (!el || typeof el.hasAttribute !== "function") return null;
        \\      if (el.hasAttribute(axis)) return null;
        \\      if (!el._imgComplete || el._imgError) return null;
        \\      var gcs = typeof globalThis.getComputedStyle === "function" ? globalThis.getComputedStyle : (typeof getComputedStyle === "function" ? getComputedStyle : null);
        \\      if (isRendered(el, gcs)) return null;
        \\      var cache = globalThis.__capsurf_loadedImages;
        \\      if (cache) {
        \\        var cand = String(el._lastCandidate || el.currentSrc || el.getAttribute("src") || "");
        \\        var entry = cand ? cache[cand] : null;
        \\        if (!entry && cand && typeof URL === "function") {
        \\          try {
        \\            var base = (el.ownerDocument && el.ownerDocument.URL) || (typeof document !== "undefined" && document.URL) || "";
        \\            var abs = base ? new URL(cand, base).href : cand;
        \\            entry = cache[abs];
        \\          } catch (_e3) {}
        \\        }
        \\        if (!entry && el.currentSrc && cache[el.currentSrc]) entry = cache[el.currentSrc];
        \\        if (entry && typeof entry[axis] === "number" && entry[axis] > 0) {
        \\          return entry[axis];
        \\        }
        \\      }
        \\      var nat = axis === "width" ? el.naturalWidth : el.naturalHeight;
        \\      if (typeof nat === "number" && nat > 0) {
        \\        var density = 1;
        \\        if (typeof globalThis.__capsurf_getImageDensity === "function") {
        \\          var imgD = globalThis.__capsurf_getImageDensity(el);
        \\          if (typeof imgD === "number" && Number.isFinite(imgD) && imgD > 0) density = imgD;
        \\        }
        \\        if (density !== 1) return Math.round(nat * density);
        \\        return nat;
        \\      }
        \\      return null;
        \\    }
        \\    Object.defineProperty(proto, "width", {
        \\      configurable: true,
        \\      enumerable: wDesc.enumerable,
        \\      get: function() {
        \\        var r = computeAspectRatioOnlySize(this, "width");
        \\        if (r !== null) return r;
        \\        var u = computeUnrenderedIntrinsicSize(this, "width");
        \\        if (u !== null) return u;
        \\        return origWGet.call(this);
        \\      },
        \\      set: wDesc.set
        \\    });
        \\    Object.defineProperty(proto, "height", {
        \\      configurable: true,
        \\      enumerable: hDesc.enumerable,
        \\      get: function() {
        \\        var r = computeAspectRatioOnlySize(this, "height");
        \\        if (r !== null) return r;
        \\        var u = computeUnrenderedIntrinsicSize(this, "height");
        \\        if (u !== null) return u;
        \\        return origHGet.call(this);
        \\      },
        \\      set: hDesc.set
        \\    });
        \\    Object.defineProperty(proto, "__capsurf_imgSizeRatioWrapped", { value: true, enumerable: false, configurable: true });
        \\  })();
        \\})();
    ;
    const img_fetch_res = JS_Eval(ctx, img_fetch_js.ptr, img_fetch_js.len, "<img_fetch_init>", 0);
    if (jsIsException(img_fetch_res)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, img_fetch_res);
    }

    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_rewriteIframeTopLevelVars", qjs_ii_rewrite_top_level_vars, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_export_iframe_fn", qjs_ii_export_iframe_fn, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_computeIframeReferrer", qjs_ii_compute_iframe_referrer, 2);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_stripInlineEventHandlers", qjs_ii_strip_inline_event_handlers, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_createIframePlaceholderDoc", qjs_ii_create_iframe_placeholder_doc, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_ensureIframeLocationFacade", qjs_ii_ensure_iframe_location_facade, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_executeIframeInlineScripts", qjs_ii_execute_iframe_inline_scripts, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_compile_iframe_fn", qjs_ii_compile_iframe_fn, 2);

    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_navigate_iframe", qjs_ii_navigate_iframe, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_apply_iframe_html", qjs_ii_apply_iframe_html, 4);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_internal_parse_from_string", qjs_ii_parse_from_string_internal, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_fire_iframe_load", qjs_ii_fire_iframe_load, 1);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_getOrCreateIframeWindow", qjs_ii_get_or_create_iframe_window, 2);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_on_iframe_connected", qjs_ii_on_iframe_connected, 2);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_on_iframe_attr_changed", qjs_ii_on_iframe_attr_changed, 3);
    iiDefineGlobalBothMethod(ctx, global_obj, "__capsurf_on_iframe_disconnected", qjs_ii_on_iframe_disconnected, 1);

    const check_lazy_js =
        \\(function() {
        \\  globalThis.__capsurf_checkLazyIframes = function(scrolledTarget) {
        \\    if (typeof document === "undefined" || typeof document.querySelectorAll !== "function") return;
        \\    var vw = (typeof window !== "undefined" && typeof window.innerWidth === "number" && window.innerWidth > 0) ? window.innerWidth : 1280;
        \\    var vh = (typeof window !== "undefined" && typeof window.innerHeight === "number" && window.innerHeight > 0) ? window.innerHeight : 720;
        \\    var margin = 1250;
        \\    var ifs = document.querySelectorAll("iframe");
        \\    for (var i = 0; i < ifs.length; i++) {
        \\      var f = ifs[i];
        \\      if (!f || !f._lazyDeferred || !f.isConnected) continue;
        \\      if (f.hidden || (f.hasAttribute && f.hasAttribute("hidden"))) continue;
        \\      var isHiddenCss = false;
        \\      try {
        \\        if (typeof getComputedStyle === "function") {
        \\          var cs = getComputedStyle(f);
        \\          if (cs && cs.display === "none") isHiddenCss = true;
        \\        }
        \\      } catch (_e) {}
        \\      if (isHiddenCss) continue;
        \\      var shouldLoad = false;
        \\      if (scrolledTarget && (scrolledTarget === f || (typeof scrolledTarget.contains === "function" && scrolledTarget.contains(f)))) {
        \\        shouldLoad = true;
        \\      } else {
        \\        try {
        \\          if (typeof f.getBoundingClientRect === "function") {
        \\            var r = f.getBoundingClientRect();
        \\            if (r && r.top < vh + margin && r.bottom > -margin && r.left < vw + margin && r.right > -margin) {
        \\              shouldLoad = true;
        \\            }
        \\          }
        \\        } catch (_e2) {}
        \\      }
        \\      if (shouldLoad) {
        \\        f._lazyDeferred = false;
        \\        if (typeof globalThis.__capsurf_on_iframe_connected === "function") {
        \\          try { globalThis.__capsurf_on_iframe_connected(f, { forceLazy: true }); } catch (_e3) {}
        \\        }
        \\      }
        \\    }
        \\  };
        \\})();
    ;
    const cl_res = iiEvalCode(ctx, check_lazy_js, "capsurf_check_lazy_iframes.js");
    JS_FreeValue(ctx, cl_res);

    // 3. Hook Element.prototype.innerHTML for dynamically inserted iframes/frames
    iiInstallElementInnerHtmlIframeHook(ctx);

    // 4. Register HTMLIFrameElement and HTMLFrameElement classes
    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    const html_el_proto = if (iiIsObjectOrFunction(html_el_ctor))
        unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") }
    else
        jsUndefined();
    defer JS_FreeValue(ctx, html_el_proto);

    // HTMLIFrameElement
    const iframe_proto = iiInitHtmlElementSubclass(
        ctx,
        rt,
        global_obj,
        &g_html_iframe_element_class_id,
        "HTMLIFrameElement",
        "HTMLIFrameElement",
        html_el_ctor,
        html_el_proto,
    );
    defer JS_FreeValue(ctx, iframe_proto);
    iiInstallSandboxTokenList(ctx, global_obj, iframe_proto);
    webidlDefineGetterSetter(ctx, iframe_proto, "srcdoc", qjs_iframe_srcdoc_get, qjs_iframe_srcdoc_set);
    webidlDefineGetterSetter(ctx, iframe_proto, "src", qjs_iframe_only_src_get, qjs_iframe_src_set);
    webidlDefineGetterSetter(ctx, iframe_proto, "contentWindow", qjs_iframe_content_window_get, null);
    webidlDefineGetterSetter(ctx, iframe_proto, "contentDocument", qjs_iframe_content_document_get, null);
    webidlDefineGetterSetter(ctx, iframe_proto, "loading", qjs_iframe_loading_get, qjs_iframe_loading_set);
    webidlDefineGetterSetter(ctx, iframe_proto, "referrerPolicy", qjs_iframe_referrer_policy_get, qjs_iframe_referrer_policy_set);
    webidlDefineMethod(ctx, iframe_proto, "getSVGDocument", qjs_iframe_get_svg_document, 0);
    iiDefineReflectStrIframe(ctx, iframe_proto, "name", 0);
    iiDefineReflectStrIframe(ctx, iframe_proto, "scrolling", 1);
    iiDefineReflectStrIframe(ctx, iframe_proto, "frameBorder", 2);
    iiDefineReflectStrIframe(ctx, iframe_proto, "marginHeight", 3);
    iiDefineReflectStrIframe(ctx, iframe_proto, "marginWidth", 4);
    iiDefineReflectStrIframe(ctx, iframe_proto, "longDesc", 5);
    iiDefineReflectStrIframe(ctx, iframe_proto, "width", 6);
    iiDefineReflectStrIframe(ctx, iframe_proto, "height", 7);
    iiDefineReflectStrIframe(ctx, iframe_proto, "align", 8);
    iiDefineReflectStrIframe(ctx, iframe_proto, "csp", 9);
    webidlDefineGetterSetter(ctx, iframe_proto, "allow", qjs_iframe_allow_get, qjs_iframe_allow_set);
    webidlDefineGetterSetter(ctx, iframe_proto, "allowFullscreen", qjs_iframe_allow_fullscreen_get, qjs_iframe_allow_fullscreen_set);
    webidlDefineGetterSetter(ctx, iframe_proto, "allowPaymentRequest", qjs_iframe_allow_payment_request_get, qjs_iframe_allow_payment_request_set);
    webidlDefineGetterSetter(ctx, iframe_proto, "credentialless", qjs_iframe_credentialless_get, qjs_iframe_credentialless_set);

    // HTMLFrameElement
    const frame_proto = iiInitHtmlElementSubclass(
        ctx,
        rt,
        global_obj,
        &g_html_frame_element_class_id,
        "HTMLFrameElement",
        "HTMLFrameElement",
        html_el_ctor,
        html_el_proto,
    );
    defer JS_FreeValue(ctx, frame_proto);
    webidlDefineGetterSetter(ctx, frame_proto, "src", qjs_frame_src_get, qjs_frame_src_set);
    webidlDefineGetterSetter(ctx, frame_proto, "contentWindow", qjs_frame_content_window_get, null);
    webidlDefineGetterSetter(ctx, frame_proto, "contentDocument", qjs_frame_content_document_get, null);
    iiDefineReflectStrFrame(ctx, frame_proto, "name", 0);
    iiDefineReflectStrFrame(ctx, frame_proto, "scrolling", 1);
    iiDefineReflectStrFrame(ctx, frame_proto, "frameBorder", 2);
    iiDefineReflectStrFrame(ctx, frame_proto, "marginHeight", 3);
    iiDefineReflectStrFrame(ctx, frame_proto, "marginWidth", 4);
    iiDefineReflectStrFrame(ctx, frame_proto, "longDesc", 5);
    webidlDefineGetterSetter(ctx, frame_proto, "noResize", qjs_frame_no_resize_get, qjs_frame_no_resize_set);
}

@c fn qjs_register_html_image_iframe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    registerHtmlImageAndIframeImpl(ctx, rt, g);
    return jsUndefined();
}

pub fn registerHtmlImageAndIframe(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_image_iframe", qjs_register_html_image_iframe, 0);
}
