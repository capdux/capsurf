// src/js/impl/request_response_impl.cp
// Native CP implementation for Fetch API Request and Response

import {
    isSafelistMethod,
    isHttpToken,
} from "../../net/cors.cp";
import { OwnedBytes } from "cap:col";
import {
    ReferrerPolicy,
    parseReferrerPolicy,
} from "../../net/referrer_policy.cp";
import {
    headersGetClassId,
} from "./fetch_impl.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_FreeAtom,
    JS_NewAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_ParseJSON,
    JS_JSONStringify,
    JS_NewPromiseCapability,
    JS_NewUint8ArrayCopy,
    JS_NewArrayBufferCopy,
    JS_GetUint8Array,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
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
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowRangeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlExtractBytes,
} from "../webidl_runtime.cp";

@c {
    fn JS_HasProperty(ctx: *JSContext, obj: JSValue, prop: u32): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_GetClassProto(ctx: *JSContext, class_id: u32): JSValue;
}

// ---------------------------------------------------------------------------
// Data Structures & Class IDs
// ---------------------------------------------------------------------------

pub struct RequestData {
    url: []u8,
    method: []u8,
    mode: []u8,
    credentials: []u8,
    cache: []u8,
    redirect: []u8,
    referrer_policy: []u8,
    referrer: []u8,
    destination: []u8,
    integrity: []u8,
    duplex: []u8,
    raw_mime_type: []u8,
    keepalive: bool,
    is_reload_navigation: bool,
    is_history_navigation: bool,
    body_used: bool,
    priority: []u8,
    headers_obj: JSValue,
    body_val: JSValue,
    body_stream: JSValue,
    signal_obj: JSValue,
    blob_obj: JSValue,
}

pub struct ResponseData {
    status: i32,
    status_text: []u8,
    ok: bool,
    res_type: []u8,
    url: []u8,
    redirected: bool,
    body_used: bool,
    raw_mime_type: []u8,
    headers_obj: JSValue,
    body_val: JSValue,
    body_stream: JSValue,
    signal_obj: JSValue,
}

let g_empty_u8: [0]u8 = [];
let g_request_class_id: u32 = 0;
let g_response_class_id: u32 = 0;

pub fn requestGetClassId(): u32 {
    return g_request_class_id;
}

pub fn responseGetClassId(): u32 {
    return g_response_class_id;
}

// ---------------------------------------------------------------------------
// Memory & String Helpers
// ---------------------------------------------------------------------------

fn rrAllocCopy(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let out = OwnedBytes.fromSlice(alloc, s) catch return g_empty_u8[0..0];
    let empty_bytes: [0]u8 = [];
    const owned = out.toOwnedSlice() catch return empty_bytes[0..0];
    return owned;
}

fn rrFreeSlice(alloc: std.mem.Allocator, s: []u8) {
    // Companion free for slices stored on QuickJS GC opaque RequestData / ResponseData.
    if (s.len > 0) {
        unsafe { alloc.free(s); }
    }
}

fn rrAllocUpper(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let out = OwnedBytes.init(alloc);
    out.reserve(s.len) catch return g_empty_u8[0..0];
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out.appendByte(std.ascii.toUpper(s[i])) catch return g_empty_u8[0..0];
    }
    let empty_bytes: [0]u8 = [];
    const owned = out.toOwnedSlice() catch return empty_bytes[0..0];
    return owned;
}

fn rrToStringSlice(ctx: *JSContext, val: JSValue, out_len: *usize): [*]const u8!? {
    return JS_ToCStringLen2(ctx, out_len, val, 0);
}

fn rrHasOwnProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    const hop = unsafe { JS_GetPropertyStr(ctx, proto, "hasOwnProperty") };
    defer JS_FreeValue(ctx, hop);
    if (!JS_IsFunction(ctx, hop)) return false;
    const key_val = jsNewString(ctx, std.mem.span(name));
    let args: [1]JSValue = [key_val];
    const res = JS_Call(ctx, hop, obj, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, key_val);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn rrHasProperty(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const atom = JS_NewAtom(ctx, name);
    const r = JS_HasProperty(ctx, obj, atom);
    JS_FreeAtom(ctx, atom);
    return r > 0;
}

fn rrIsInstanceOfGlobal(ctx: *JSContext, val: JSValue, ctor_name: [*:0]const u8): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return false;
    const r = JS_IsInstanceOf(ctx, val, ctor);
    if (r < 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    return r > 0;
}

fn rrIsArrayBufferOrView(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    let ab_len: usize = 0;
    if (JS_GetArrayBuffer(ctx, &ab_len, val) != null) return true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
    defer JS_FreeValue(ctx, ab_ctor);
    const is_view_fn = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "isView") };
    defer JS_FreeValue(ctx, is_view_fn);
    if (!JS_IsFunction(ctx, is_view_fn)) return false;
    let args: [1]JSValue = [val];
    const res = JS_Call(ctx, is_view_fn, ab_ctor, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn rrIsReadableStreamLike(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    if (rrIsInstanceOfGlobal(ctx, val, "ReadableStream")) return true;
    const get_reader = unsafe { JS_GetPropertyStr(ctx, val, "getReader") };
    defer JS_FreeValue(ctx, get_reader);
    if (!JS_IsFunction(ctx, get_reader)) return false;
    const tee_fn = unsafe { JS_GetPropertyStr(ctx, val, "tee") };
    defer JS_FreeValue(ctx, tee_fn);
    return JS_IsFunction(ctx, tee_fn);
}

fn rrIsStreamLockedOrDisturbed(ctx: *JSContext, stream: JSValue, check_disturbed: bool): bool {
    if (stream.tag != JS_TAG_OBJECT) return false;
    const locked_val = unsafe { JS_GetPropertyStr(ctx, stream, "locked") };
    const is_locked = jsToBool(ctx, locked_val);
    JS_FreeValue(ctx, locked_val);
    if (is_locked) return true;
    if (check_disturbed) {
        const dist_val = unsafe { JS_GetPropertyStr(ctx, stream, "_disturbed") };
        const is_dist = jsToBool(ctx, dist_val);
        JS_FreeValue(ctx, dist_val);
        if (is_dist) return true;
    }
    return false;
}

fn rrMakeResolvedPromise(ctx: *JSContext, val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) {
        JS_FreeValue(ctx, val);
        return promise;
    }
    let args: [1]JSValue = [val];
    const r = JS_Call(ctx, funcs[0], jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn rrMakeRejectedPromise(ctx: *JSContext, err_val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) {
        JS_FreeValue(ctx, err_val);
        return promise;
    }
    let args: [1]JSValue = [err_val];
    const r = JS_Call(ctx, funcs[1], jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn rrMakeTypeErrorVal(ctx: *JSContext, msg: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "TypeError") };
    defer JS_FreeValue(ctx, ctor);
    const msg_val = jsNewString(ctx, msg);
    let args: [1]JSValue = [msg_val];
    const err_obj = JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, msg_val);
    return err_obj;
}

fn rrMakeAbortReason(ctx: *JSContext, signal: JSValue): JSValue {
    const reason = unsafe { JS_GetPropertyStr(ctx, signal, "reason") };
    if (!jsIsUndefined(reason)) return reason;
    JS_FreeValue(ctx, reason);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        const msg_val = jsNewString(ctx, "The operation was aborted.");
        const name_val = jsNewString(ctx, "AbortError");
        let args: [2]JSValue = [msg_val, name_val];
        const exc = JS_CallConstructor(ctx, ctor, 2, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, msg_val);
        JS_FreeValue(ctx, name_val);
        return exc;
    }
    return rrMakeTypeErrorVal(ctx, "The operation was aborted.");
}

fn rrIsSignalAborted(ctx: *JSContext, signal: JSValue): bool {
    if (signal.tag != JS_TAG_OBJECT) return false;
    const aborted_val = unsafe { JS_GetPropertyStr(ctx, signal, "aborted") };
    const b = jsToBool(ctx, aborted_val);
    JS_FreeValue(ctx, aborted_val);
    return b;
}

fn rrNewHeaders(ctx: *JSContext, init_arg: JSValue, guard_str: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const hdr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Headers") };
    defer JS_FreeValue(ctx, hdr_ctor);
    let empty_args: [0]JSValue = [];
    const hdr_obj = JS_CallConstructor(ctx, hdr_ctor, 0, unsafe { @ptrCast(&empty_args) });
    if (jsIsException(hdr_obj)) return hdr_obj;
    if (guard_str.len > 0) {
        const g_val = jsNewString(ctx, guard_str);
        unsafe { * = JS_SetPropertyStr(ctx, hdr_obj, "_guard", g_val); }
    }
    if (!jsIsUndefined(init_arg)) {
        let args: [1]JSValue = [init_arg];
        const tmp_hdr = JS_CallConstructor(ctx, hdr_ctor, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(tmp_hdr)) {
            JS_FreeValue(ctx, hdr_obj);
            return tmp_hdr;
        }
        defer JS_FreeValue(ctx, tmp_hdr);
        const entries_fn = unsafe { JS_GetPropertyStr(ctx, tmp_hdr, "entries") };
        const append_fn = unsafe { JS_GetPropertyStr(ctx, hdr_obj, "append") };
        defer JS_FreeValue(ctx, entries_fn);
        defer JS_FreeValue(ctx, append_fn);
        if (JS_IsFunction(ctx, entries_fn) && JS_IsFunction(ctx, append_fn)) {
            const it = JS_Call(ctx, entries_fn, tmp_hdr, 0, unsafe { @ptrCast(&empty_args) });
            if (jsIsException(it)) {
                JS_FreeValue(ctx, hdr_obj);
                return it;
            }
            defer JS_FreeValue(ctx, it);
            const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
            defer JS_FreeValue(ctx, next_fn);
            if (JS_IsFunction(ctx, next_fn)) {
                while (true) {
                    const step = JS_Call(ctx, next_fn, it, 0, unsafe { @ptrCast(&empty_args) });
                    if (jsIsException(step)) {
                        JS_FreeValue(ctx, hdr_obj);
                        return step;
                    }
                    const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                    const is_done = jsToBool(ctx, done_v);
                    JS_FreeValue(ctx, done_v);
                    if (is_done) {
                        JS_FreeValue(ctx, step);
                        break;
                    }
                    const pair = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                    JS_FreeValue(ctx, step);
                    const k = unsafe { JS_GetPropertyUint32(ctx, pair, 0) };
                    const v = unsafe { JS_GetPropertyUint32(ctx, pair, 1) };
                    JS_FreeValue(ctx, pair);
                    let app_args: [2]JSValue = [k, v];
                    const app_res = JS_Call(ctx, append_fn, hdr_obj, 2, unsafe { @ptrCast(&app_args[0]) });
                    JS_FreeValue(ctx, k);
                    JS_FreeValue(ctx, v);
                    if (jsIsException(app_res)) {
                        JS_FreeValue(ctx, hdr_obj);
                        return app_res;
                    }
                    JS_FreeValue(ctx, app_res);
                }
            }
        }
    }
    return hdr_obj;
}

fn rrHeadersGet(ctx: *JSContext, headers_obj: JSValue, name: [*:0]const u8): JSValue {
    const get_fn = unsafe { JS_GetPropertyStr(ctx, headers_obj, "get") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsNull();
    const k = jsNewString(ctx, std.mem.span(name));
    let args: [1]JSValue = [k];
    const res = JS_Call(ctx, get_fn, headers_obj, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, k);
    return res;
}

fn rrHeadersHas(ctx: *JSContext, headers_obj: JSValue, name: [*:0]const u8): bool {
    const has_fn = unsafe { JS_GetPropertyStr(ctx, headers_obj, "has") };
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const k = jsNewString(ctx, std.mem.span(name));
    let args: [1]JSValue = [k];
    const res = JS_Call(ctx, has_fn, headers_obj, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, k);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn rrHeadersSet(ctx: *JSContext, headers_obj: JSValue, name: [*:0]const u8, val: []const u8): bool {
    const set_fn = unsafe { JS_GetPropertyStr(ctx, headers_obj, "set") };
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return false;
    const k = jsNewString(ctx, std.mem.span(name));
    const v = jsNewString(ctx, val);
    let args: [2]JSValue = [k, v];
    const res = JS_Call(ctx, set_fn, headers_obj, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, k);
    JS_FreeValue(ctx, v);
    if (jsIsException(res)) return false;
    JS_FreeValue(ctx, res);
    return true;
}

fn rrIsHttpWhitespace(c: u8): bool {
    return c == 0x09 || c == 0x0a || c == 0x0d || c == 0x20;
}

fn rrIsHttpTokenByte(c: u8): bool {
    if (c >= 'a' && c <= 'z') return true;
    if (c >= 'A' && c <= 'Z') return true;
    if (c >= '0' && c <= '9') return true;
    return switch (c) {
        '!', '#', '$', '%', '&', '\'', '*', '+', '-', '.', '^', '_', '`', '|', '~' => true,
        * => false,
    };
}

fn rrIsAllHttpToken(s: []const u8): bool {
    if (s.len == 0) return false;
    for (c of s) {
        if (!rrIsHttpTokenByte(c)) return false;
    }
    return true;
}

fn rrIsAllHttpQuotedStringTokenUtf8(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        const b0 = s[i];
        if (b0 < 0x80) {
            if (b0 != 0x09 && (b0 < 0x20 || b0 > 0x7e)) return false;
            i += 1;
        } else if ((b0 == 0xc2 || b0 == 0xc3) && i + 1 < s.len && (s[i + 1] & 0xc0) == 0x80) {
            // UTF-8 encoding of U+0080..U+00FF (valid HTTP quoted-string token code points)
            i += 2;
        } else {
            // Code point > 0xFF or invalid UTF-8
            return false;
        }
    }
    return true;
}

fn rrSeenNamesContains(seen_buf: []const u8, name: []const u8): bool {
    let start: usize = 0;
    let i: usize = 0;
    while (i <= seen_buf.len) : (i += 1) {
        if (i == seen_buf.len || seen_buf[i] == 0) {
            if (i > start && std.mem.eql(u8, seen_buf[start..i], name)) return true;
            start = i + 1;
        }
    }
    return false;
}

fn rrParseAndSerializeMime(alloc: std.mem.Allocator, raw: []const u8): []u8 {
    // WHATWG MIME Sniffing: parse a MIME type + serialize a MIME type
    let s_start: usize = 0;
    while (s_start < raw.len && rrIsHttpWhitespace(raw[s_start])) : (s_start += 1) {}
    let s_end: usize = raw.len;
    while (s_end > s_start && rrIsHttpWhitespace(raw[s_end - 1])) : (s_end -= 1) {}
    if (s_start >= s_end) return rrAllocCopy(alloc, "");
    const input = raw[s_start..s_end];

    // 1. Collect type until '/'
    let pos: usize = 0;
    while (pos < input.len && input[pos] != '/') : (pos += 1) {}
    const type_part = input[0..pos];
    if (!rrIsAllHttpToken(type_part)) return rrAllocCopy(alloc, "");
    if (pos >= input.len) return rrAllocCopy(alloc, "");
    pos += 1; // skip '/'

    // 2. Collect subtype until ';'
    const sub_start = pos;
    while (pos < input.len && input[pos] != ';') : (pos += 1) {}
    let sub_end = pos;
    while (sub_end > sub_start && rrIsHttpWhitespace(input[sub_end - 1])) : (sub_end -= 1) {}
    const subtype_part = input[sub_start..sub_end];
    if (!rrIsAllHttpToken(subtype_part)) return rrAllocCopy(alloc, "");

    let out = OwnedBytes.init(alloc);
    out.reserve(input.len + 16) catch return rrAllocCopy(alloc, "");
    for (c of type_part) {
        out.appendByte(std.ascii.toLower(c)) catch return rrAllocCopy(alloc, "");
    }
    out.appendByte('/') catch return rrAllocCopy(alloc, "");
    for (c of subtype_part) {
        out.appendByte(std.ascii.toLower(c)) catch return rrAllocCopy(alloc, "");
    }

    let seen_names = OwnedBytes.init(alloc);
    let name_buf = OwnedBytes.init(alloc);
    let val_buf = OwnedBytes.init(alloc);

    // 3. Parse parameters
    while (pos < input.len) {
        // Advance past ';'
        pos += 1;
        // Skip HTTP whitespace
        while (pos < input.len && rrIsHttpWhitespace(input[pos])) : (pos += 1) {}

        // Collect parameter name until ';' or '='
        name_buf.clear();
        while (pos < input.len && input[pos] != ';' && input[pos] != '=') : (pos += 1) {
            name_buf.appendByte(std.ascii.toLower(input[pos])) catch return rrAllocCopy(alloc, "");
        }
        if (pos < input.len) {
            if (input[pos] == ';') continue;
            pos += 1; // skip '='
        }
        if (pos >= input.len) break;

        // Collect parameter value
        val_buf.clear();
        if (input[pos] == '"') {
            pos += 1; // skip opening '"'
            while (pos < input.len) {
                const ch = input[pos];
                if (ch == '"') {
                    pos += 1;
                    break;
                }
                if (ch == '\\') {
                    pos += 1;
                    if (pos >= input.len) {
                        val_buf.appendByte('\\') catch return rrAllocCopy(alloc, "");
                        break;
                    }
                    // Copy the escaped code point (full UTF-8 sequence)
                    const eb = input[pos];
                    let seq_len: usize = 1;
                    if ((eb & 0xe0) == 0xc0 && pos + 1 < input.len) {
                        seq_len = 2;
                    } else if ((eb & 0xf0) == 0xe0 && pos + 2 < input.len) {
                        seq_len = 3;
                    } else if ((eb & 0xf8) == 0xf0 && pos + 3 < input.len) {
                        seq_len = 4;
                    }
                    val_buf.appendSlice(input[pos .. pos + seq_len]) catch return rrAllocCopy(alloc, "");
                    pos += seq_len;
                } else {
                    val_buf.appendByte(ch) catch return rrAllocCopy(alloc, "");
                    pos += 1;
                }
            }
            // Skip trailing junk until ';'
            while (pos < input.len && input[pos] != ';') : (pos += 1) {}
        } else {
            const v_start = pos;
            while (pos < input.len && input[pos] != ';') : (pos += 1) {}
            let v_end = pos;
            while (v_end > v_start && rrIsHttpWhitespace(input[v_end - 1])) : (v_end -= 1) {}
            if (v_end <= v_start) continue;
            val_buf.appendSlice(input[v_start..v_end]) catch return rrAllocCopy(alloc, "");
        }

        const param_name = name_buf.items;
        const param_val = val_buf.items;
        if (param_name.len == 0) continue;
        if (!rrIsAllHttpToken(param_name)) continue;
        if (!rrIsAllHttpQuotedStringTokenUtf8(param_val)) continue;
        if (rrSeenNamesContains(seen_names.items, param_name)) continue;

        seen_names.appendSlice(param_name) catch return rrAllocCopy(alloc, "");
        seen_names.appendByte(0) catch return rrAllocCopy(alloc, "");

        // Serialize parameter
        out.appendByte(';') catch return rrAllocCopy(alloc, "");
        out.appendSlice(param_name) catch return rrAllocCopy(alloc, "");
        out.appendByte('=') catch return rrAllocCopy(alloc, "");
        if (rrIsAllHttpToken(param_val)) {
            out.appendSlice(param_val) catch return rrAllocCopy(alloc, "");
        } else {
            out.appendByte('"') catch return rrAllocCopy(alloc, "");
            for (b of param_val) {
                if (b == '"' || b == '\\') {
                    out.appendByte('\\') catch return rrAllocCopy(alloc, "");
                }
                out.appendByte(b) catch return rrAllocCopy(alloc, "");
            }
            out.appendByte('"') catch return rrAllocCopy(alloc, "");
        }
    }

    let empty_bytes: [0]u8 = [];
    const owned = out.toOwnedSlice() catch return empty_bytes[0..0];
    return owned;
}

fn rrExtractMimeFromHeaders(ctx: *JSContext, headers_obj: JSValue, alloc: std.mem.Allocator): []u8 {
    const ct_val = rrHeadersGet(ctx, headers_obj, "content-type");
    defer JS_FreeValue(ctx, ct_val);
    if (jsIsNull(ct_val) || jsIsUndefined(ct_val) || jsIsException(ct_val)) {
        return rrAllocCopy(alloc, "");
    }
    let len: usize = 0;
    const ptr = rrToStringSlice(ctx, ct_val, &len);
    if (ptr == null) return rrAllocCopy(alloc, "");
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return rrParseAndSerializeMime(alloc, s);
}

fn rrGetBaseUrl(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag == JS_TAG_OBJECT) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (href.tag == JS_TAG_STRING) {
            let len: usize = 0;
            const p = rrToStringSlice(ctx, href, &len);
            if (p != null) {
                const s = unsafe { p.?[0..len] };
                const is_blank = std.mem.eql(u8, s, "about:blank");
                JS_FreeCString(ctx, p);
                if (!is_blank) return href;
            }
        }
        JS_FreeValue(ctx, href);
    }
    return jsNewString(ctx, "http://localhost/");
}

fn rrIsValidReferrerPolicy(s: []const u8): bool {
    if (s.len == 0) return true;
    if (std.mem.eql(u8, s, "no-referrer")) return true;
    if (std.mem.eql(u8, s, "no-referrer-when-downgrade")) return true;
    if (std.mem.eql(u8, s, "same-origin")) return true;
    if (std.mem.eql(u8, s, "origin")) return true;
    if (std.mem.eql(u8, s, "strict-origin")) return true;
    if (std.mem.eql(u8, s, "origin-when-cross-origin")) return true;
    if (std.mem.eql(u8, s, "strict-origin-when-cross-origin")) return true;
    if (std.mem.eql(u8, s, "unsafe-url")) return true;
    * = parseReferrerPolicy(s);
    return false;
}

fn rrResolveRequestReferrer(ctx: *JSContext, raw_ref: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const p = rrToStringSlice(ctx, raw_ref, &len);
    if (p == null) return null;
    defer JS_FreeCString(ctx, p);
    const s = unsafe { p.?[0..len] };
    if (s.len == 0 || std.mem.eql(u8, s, "no-referrer")) {
        return rrAllocCopy(alloc, "");
    }
    if (std.mem.eql(u8, s, "client") || std.mem.eql(u8, s, "about:client")) {
        return rrAllocCopy(alloc, "about:client");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    const base_val = rrGetBaseUrl(ctx);
    defer JS_FreeValue(ctx, base_val);
    const s_val = jsNewString(ctx, s);
    let args: [2]JSValue = [s_val, base_val];
    const parsed = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, s_val);
    if (jsIsException(parsed)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        let msg_buf: [512]u8 = undefined;
        const msg = std.fmt.bufPrint(&msg_buf, "Failed to construct 'Request': Invalid referrer URL '{s}'", .{s}) catch "Failed to construct 'Request': Invalid referrer URL";
        * = webidlThrowTypeError(ctx, msg);
        return null;
    }
    defer JS_FreeValue(ctx, parsed);

    const parsed_origin = unsafe { JS_GetPropertyStr(ctx, parsed, "origin") };
    defer JS_FreeValue(ctx, parsed_origin);
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag == JS_TAG_OBJECT) {
        const cur_origin = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
        defer JS_FreeValue(ctx, cur_origin);
        let co_len: usize = 0;
        const co_ptr = rrToStringSlice(ctx, cur_origin, &co_len);
        if (co_ptr != null) {
            const co = unsafe { co_ptr.?[0..co_len] };
            let po_len: usize = 0;
            const po_ptr = rrToStringSlice(ctx, parsed_origin, &po_len);
            let same = true;
            if (co.len > 0 && !std.mem.eql(u8, co, "null") && po_ptr != null) {
                const po = unsafe { po_ptr.?[0..po_len] };
                if (!std.mem.eql(u8, po, co)) {
                    same = false;
                }
            }
            if (po_ptr != null) JS_FreeCString(ctx, po_ptr);
            JS_FreeCString(ctx, co_ptr);
            if (!same) {
                return rrAllocCopy(alloc, "about:client");
            }
        }
    }

    const href_val = unsafe { JS_GetPropertyStr(ctx, parsed, "href") };
    defer JS_FreeValue(ctx, href_val);
    let h_len: usize = 0;
    const h_ptr = rrToStringSlice(ctx, href_val, &h_len);
    if (h_ptr == null) return rrAllocCopy(alloc, "");
    defer JS_FreeCString(ctx, h_ptr);
    return rrAllocCopy(alloc, unsafe { h_ptr.?[0..h_len] });
}

// ---------------------------------------------------------------------------
// Stream & Body Reading Helpers
// ---------------------------------------------------------------------------

@c fn rr_stream_start_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsUndefined();
    const controller = unsafe { argv[0] };
    const raw_body = unsafe { func_data[0] };

    // 1. Uint8Array
    let u8_len: usize = 0;
    if (JS_GetUint8Array(ctx, &u8_len, raw_body) != null) {
        if (u8_len > 0) {
            const enq = unsafe { JS_GetPropertyStr(ctx, controller, "enqueue") };
            let args: [1]JSValue = [raw_body];
            const r = JS_Call(ctx, enq, controller, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, enq);
        }
        const cls = unsafe { JS_GetPropertyStr(ctx, controller, "close") };
        let empty_args: [0]JSValue = [];
        const r2 = JS_Call(ctx, cls, controller, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, r2);
        JS_FreeValue(ctx, cls);
        return jsUndefined();
    }

    // 2. ArrayBuffer or View
    if (rrIsArrayBufferOrView(ctx, raw_body)) {
        const alloc = std.heap.c_allocator;
        if (bytes := webidlExtractBytes(ctx, raw_body, alloc)) {
            defer unsafe { alloc.free(bytes); }
            if (bytes.len > 0) {
                const u8_val = unsafe { JS_NewUint8ArrayCopy(ctx, bytes.ptr, bytes.len) };
                const enq = unsafe { JS_GetPropertyStr(ctx, controller, "enqueue") };
                let args: [1]JSValue = [u8_val];
                const r = JS_Call(ctx, enq, controller, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, enq);
                JS_FreeValue(ctx, u8_val);
            }
        }
        const cls = unsafe { JS_GetPropertyStr(ctx, controller, "close") };
        let empty_args: [0]JSValue = [];
        const r2 = JS_Call(ctx, cls, controller, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, r2);
        JS_FreeValue(ctx, cls);
        return jsUndefined();
    }

    // 3. String
    if (raw_body.tag == JS_TAG_STRING) {
        let slen: usize = 0;
        const sptr = rrToStringSlice(ctx, raw_body, &slen);
        if (sptr != null) {
            if (slen > 0) {
                const u8_val = unsafe { JS_NewUint8ArrayCopy(ctx, sptr.?, slen) };
                const enq = unsafe { JS_GetPropertyStr(ctx, controller, "enqueue") };
                let args: [1]JSValue = [u8_val];
                const r = JS_Call(ctx, enq, controller, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, enq);
                JS_FreeValue(ctx, u8_val);
            }
            JS_FreeCString(ctx, sptr);
        }
        const cls = unsafe { JS_GetPropertyStr(ctx, controller, "close") };
        let empty_args: [0]JSValue = [];
        const r2 = JS_Call(ctx, cls, controller, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, r2);
        JS_FreeValue(ctx, cls);
        return jsUndefined();
    }

    // 4. Async fallback (Blob etc.)
    const prom = rrReadBodyAsUint8Array(ctx, raw_body);
    const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
    defer JS_FreeValue(ctx, then_fn);
    defer JS_FreeValue(ctx, prom);
    if (JS_IsFunction(ctx, then_fn)) {
        let cb_data: [1]JSValue = [controller];
        const on_ok = unsafe { JS_NewCFunctionData2(ctx, rr_stream_async_ok_cb, "onFulfilled", 1, 0, 1, @ptrCast(&cb_data[0])) };
        const on_err = unsafe { JS_NewCFunctionData2(ctx, rr_stream_async_err_cb, "onRejected", 1, 0, 1, @ptrCast(&cb_data[0])) };
        let targs: [2]JSValue = [on_ok, on_err];
        const r = JS_Call(ctx, then_fn, prom, 2, unsafe { @ptrCast(&targs[0]) });
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, on_ok);
        JS_FreeValue(ctx, on_err);
    }
    return jsUndefined();
}

@c fn rr_stream_async_ok_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const controller = unsafe { func_data[0] };
    if (argc >= 1) {
        const u8_val = unsafe { argv[0] };
        let u8_len: usize = 0;
        if (JS_GetUint8Array(ctx, &u8_len, u8_val) != null && u8_len > 0) {
            const enq = unsafe { JS_GetPropertyStr(ctx, controller, "enqueue") };
            let args: [1]JSValue = [u8_val];
            const r = JS_Call(ctx, enq, controller, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, enq);
        }
    }
    const cls = unsafe { JS_GetPropertyStr(ctx, controller, "close") };
    let empty_args: [0]JSValue = [];
    const r2 = JS_Call(ctx, cls, controller, 0, unsafe { @ptrCast(&empty_args) });
    JS_FreeValue(ctx, r2);
    JS_FreeValue(ctx, cls);
    return jsUndefined();
}

@c fn rr_stream_async_err_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const controller = unsafe { func_data[0] };
    const err_fn = unsafe { JS_GetPropertyStr(ctx, controller, "error") };
    const e_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let args: [1]JSValue = [e_val];
    const r = JS_Call(ctx, err_fn, controller, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_fn);
    return jsUndefined();
}

fn rrCreateBodyStream(ctx: *JSContext, raw_body: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const rs_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ReadableStream") };
    defer JS_FreeValue(ctx, rs_ctor);
    if (!JS_IsFunction(ctx, rs_ctor)) return jsNull();

    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const create_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "create") };
    defer JS_FreeValue(ctx, create_fn);
    let null_args: [1]JSValue = [jsNull()];
    const rs_opts = JS_Call(ctx, create_fn, obj_ctor, 1, unsafe { @ptrCast(&null_args[0]) });
    const rs_strat = JS_Call(ctx, create_fn, obj_ctor, 1, unsafe { @ptrCast(&null_args[0]) });
    defer JS_FreeValue(ctx, rs_opts);
    defer JS_FreeValue(ctx, rs_strat);

    unsafe { * = JS_SetPropertyStr(ctx, rs_opts, "type", jsNewString(ctx, "bytes")); }
    let cb_data: [1]JSValue = [raw_body];
    const start_fn = unsafe { JS_NewCFunctionData2(ctx, rr_stream_start_cb, "start", 1, 0, 1, @ptrCast(&cb_data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, rs_opts, "start", start_fn); }

    let ctor_args: [2]JSValue = [rs_opts, rs_strat];
    return JS_CallConstructor(ctx, rs_ctor, 2, unsafe { @ptrCast(&ctor_args[0]) });
}

fn rrFinishChunksToPromise(ctx: *JSContext, chunks: JSValue, resolve_fn: JSValue) {
    const len_val = unsafe { JS_GetPropertyStr(ctx, chunks, "length") };
    let arr_len_f: f64 = 0;
    * = JS_ToFloat64(ctx, &arr_len_f, len_val);
    JS_FreeValue(ctx, len_val);
    const count: u32 = @intFromFloat(arr_len_f);

    let total_len: usize = 0;
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, chunks, i);
        let item_len: usize = 0;
        * = JS_GetUint8Array(ctx, &item_len, item);
        total_len += item_len;
        JS_FreeValue(ctx, item);
    }

    const alloc = std.heap.c_allocator;
    let buf_vec = OwnedBytes.init(alloc);
    buf_vec.reserve(total_len) catch {
        const u8_empty = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) };
        let rargs: [1]JSValue = [u8_empty];
        const r = JS_Call(ctx, resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&rargs[0]) });
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, u8_empty);
        return;
    };
    let buf = buf_vec.buf[0..total_len];

    let off: usize = 0;
    i = 0;
    while (i < count) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, chunks, i);
        let item_len: usize = 0;
        if (ptr := JS_GetUint8Array(ctx, &item_len, item)) {
            if (item_len > 0) {
                @memcpy(buf[off .. off + item_len], unsafe { ptr[0..item_len] });
                off += item_len;
            }
        }
        JS_FreeValue(ctx, item);
    }

    const out_u8 = unsafe { JS_NewUint8ArrayCopy(ctx, buf.ptr, buf.len) };
    let rargs: [1]JSValue = [out_u8];
    const r = JS_Call(ctx, resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&rargs[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, out_u8);
}

// func_data = [reader, chunks, resolve_fn, reject_fn]
@c fn rr_pump_read_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const reader = unsafe { func_data[0] };
    const chunks = unsafe { func_data[1] };
    const resolve_fn = unsafe { func_data[2] };
    const reject_fn = unsafe { func_data[3] };
    if (argc < 1) return jsUndefined();
    const step = unsafe { argv[0] };
    const done_val = unsafe { JS_GetPropertyStr(ctx, step, "done") };
    const is_done = jsToBool(ctx, done_val);
    JS_FreeValue(ctx, done_val);
    if (is_done) {
        rrFinishChunksToPromise(ctx, chunks, resolve_fn);
        return jsUndefined();
    }
    const v = unsafe { JS_GetPropertyStr(ctx, step, "value") };
    defer JS_FreeValue(ctx, v);
    let v_len: usize = 0;
    if (JS_GetUint8Array(ctx, &v_len, v) == null) {
        const err_obj = rrMakeTypeErrorVal(ctx, "Body stream chunk must be a Uint8Array");
        const cancel_fn = unsafe { JS_GetPropertyStr(ctx, reader, "cancel") };
        if (JS_IsFunction(ctx, cancel_fn)) {
            let cargs: [1]JSValue = [err_obj];
            const cr = JS_Call(ctx, cancel_fn, reader, 1, unsafe { @ptrCast(&cargs[0]) });
            if (jsIsException(cr)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, cr);
            }
        }
        JS_FreeValue(ctx, cancel_fn);
        let rargs: [1]JSValue = [err_obj];
        const r = JS_Call(ctx, reject_fn, jsUndefined(), 1, unsafe { @ptrCast(&rargs[0]) });
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, err_obj);
        return jsUndefined();
    }
    const len_val = unsafe { JS_GetPropertyStr(ctx, chunks, "length") };
    let idx_f: f64 = 0;
    * = JS_ToFloat64(ctx, &idx_f, len_val);
    JS_FreeValue(ctx, len_val);
    * = JS_SetPropertyUint32(ctx, chunks, @intFromFloat(idx_f), JS_DupValue(ctx, v));

    // Continue pumping
    const read_fn = unsafe { JS_GetPropertyStr(ctx, reader, "read") };
    defer JS_FreeValue(ctx, read_fn);
    let empty_args: [0]JSValue = [];
    const prom = JS_Call(ctx, read_fn, reader, 0, unsafe { @ptrCast(&empty_args) });
    defer JS_FreeValue(ctx, prom);
    const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
    defer JS_FreeValue(ctx, then_fn);
    const self_cb = unsafe { JS_NewCFunctionData2(ctx, rr_pump_read_cb, "pump", 1, 0, 4, func_data) };
    let targs: [2]JSValue = [self_cb, reject_fn];
    const r2 = JS_Call(ctx, then_fn, prom, 2, unsafe { @ptrCast(&targs[0]) });
    JS_FreeValue(ctx, r2);
    JS_FreeValue(ctx, self_cb);
    return jsUndefined();
}

@c fn rr_pump_req_chunk_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const reader = unsafe { func_data[0] };
    const chunks = unsafe { func_data[1] };
    const resolve_fn = unsafe { func_data[2] };
    const reject_fn = unsafe { func_data[3] };
    if (argc < 1) return jsUndefined();
    const v = unsafe { argv[0] };
    let v_len: usize = 0;
    if (JS_GetUint8Array(ctx, &v_len, v) == null) {
        const err_obj = rrMakeTypeErrorVal(ctx, "Body stream chunk must be a Uint8Array");
        const cancel_fn = unsafe { JS_GetPropertyStr(ctx, reader, "cancel") };
        if (JS_IsFunction(ctx, cancel_fn)) {
            let cargs: [1]JSValue = [err_obj];
            const cr = JS_Call(ctx, cancel_fn, reader, 1, unsafe { @ptrCast(&cargs[0]) });
            if (jsIsException(cr)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, cr);
            }
        }
        JS_FreeValue(ctx, cancel_fn);
        let rargs: [1]JSValue = [err_obj];
        const r = JS_Call(ctx, reject_fn, jsUndefined(), 1, unsafe { @ptrCast(&rargs[0]) });
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, err_obj);
        return jsUndefined();
    }
    const len_val = unsafe { JS_GetPropertyStr(ctx, chunks, "length") };
    let idx_f: f64 = 0;
    * = JS_ToFloat64(ctx, &idx_f, len_val);
    JS_FreeValue(ctx, len_val);
    * = JS_SetPropertyUint32(ctx, chunks, @intFromFloat(idx_f), JS_DupValue(ctx, v));

    const req_fn = unsafe { JS_GetPropertyStr(ctx, reader, "_readRequest") };
    defer JS_FreeValue(ctx, req_fn);
    const on_chunk = unsafe { JS_NewCFunctionData2(ctx, rr_pump_req_chunk_cb, "onChunk", 1, 0, 4, func_data) };
    const on_done = unsafe { JS_NewCFunctionData2(ctx, rr_pump_req_done_cb, "onDone", 0, 0, 4, func_data) };
    let rargs: [3]JSValue = [on_chunk, on_done, reject_fn];
    const r = JS_Call(ctx, req_fn, reader, 3, unsafe { @ptrCast(&rargs[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, on_chunk);
    JS_FreeValue(ctx, on_done);
    return jsUndefined();
}

@c fn rr_pump_req_done_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const chunks = unsafe { func_data[1] };
    const resolve_fn = unsafe { func_data[2] };
    rrFinishChunksToPromise(ctx, chunks, resolve_fn);
    return jsUndefined();
}

@c fn rr_ab_to_u8_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) };
    const ab = unsafe { argv[0] };
    let ab_len: usize = 0;
    if (ptr := JS_GetArrayBuffer(ctx, &ab_len, ab)) {
        return unsafe { JS_NewUint8ArrayCopy(ctx, ptr, ab_len) };
    }
    return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) };
}

fn rrReadBodyAsUint8Array(ctx: *JSContext, body: JSValue): JSValue {
    if (jsIsNull(body) || jsIsUndefined(body)) {
        return rrMakeResolvedPromise(ctx, unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) });
    }
    if (rrIsReadableStreamLike(ctx, body)) {
        let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
        const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
        if (jsIsException(promise)) return promise;
        defer JS_FreeValue(ctx, funcs[0]);
        defer JS_FreeValue(ctx, funcs[1]);

        const get_reader = unsafe { JS_GetPropertyStr(ctx, body, "getReader") };
        let empty_args: [0]JSValue = [];
        const reader = JS_Call(ctx, get_reader, body, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, get_reader);
        if (jsIsException(reader)) {
            const exc = JS_GetException(ctx);
            let rargs: [1]JSValue = [exc];
            const r = JS_Call(ctx, funcs[1], jsUndefined(), 1, unsafe { @ptrCast(&rargs[0]) });
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, exc);
            return promise;
        }
        defer JS_FreeValue(ctx, reader);

        const chunks = JS_NewArray(ctx);
        defer JS_FreeValue(ctx, chunks);
        let cb_data: [4]JSValue = [reader, chunks, funcs[0], funcs[1]];

        const req_fn = unsafe { JS_GetPropertyStr(ctx, reader, "_readRequest") };
        if (JS_IsFunction(ctx, req_fn)) {
            const on_chunk = unsafe { JS_NewCFunctionData2(ctx, rr_pump_req_chunk_cb, "onChunk", 1, 0, 4, @ptrCast(&cb_data[0])) };
            const on_done = unsafe { JS_NewCFunctionData2(ctx, rr_pump_req_done_cb, "onDone", 0, 0, 4, @ptrCast(&cb_data[0])) };
            let rargs: [3]JSValue = [on_chunk, on_done, funcs[1]];
            const r = JS_Call(ctx, req_fn, reader, 3, unsafe { @ptrCast(&rargs[0]) });
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, on_chunk);
            JS_FreeValue(ctx, on_done);
            JS_FreeValue(ctx, req_fn);
            return promise;
        }
        JS_FreeValue(ctx, req_fn);

        const read_fn = unsafe { JS_GetPropertyStr(ctx, reader, "read") };
        defer JS_FreeValue(ctx, read_fn);
        const prom = JS_Call(ctx, read_fn, reader, 0, unsafe { @ptrCast(&empty_args) });
        defer JS_FreeValue(ctx, prom);
        const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
        defer JS_FreeValue(ctx, then_fn);
        const on_read = unsafe { JS_NewCFunctionData2(ctx, rr_pump_read_cb, "pump", 1, 0, 4, @ptrCast(&cb_data[0])) };
        let targs: [2]JSValue = [on_read, funcs[1]];
        const r = JS_Call(ctx, then_fn, prom, 2, unsafe { @ptrCast(&targs[0]) });
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, on_read);
        return promise;
    }

    if (rrIsInstanceOfGlobal(ctx, body, "Blob")) {
        const ab_fn = unsafe { JS_GetPropertyStr(ctx, body, "arrayBuffer") };
        if (JS_IsFunction(ctx, ab_fn)) {
            let empty_args: [0]JSValue = [];
            const ab_prom = JS_Call(ctx, ab_fn, body, 0, unsafe { @ptrCast(&empty_args) });
            JS_FreeValue(ctx, ab_fn);
            const then_fn = unsafe { JS_GetPropertyStr(ctx, ab_prom, "then") };
            const conv_fn = unsafe { JS_NewCFunction2(ctx, rr_ab_to_u8_cb, "toU8", 1, 0, 0) };
            let targs: [1]JSValue = [conv_fn];
            const res = JS_Call(ctx, then_fn, ab_prom, 1, unsafe { @ptrCast(&targs[0]) });
            JS_FreeValue(ctx, conv_fn);
            JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, ab_prom);
            return res;
        }
        JS_FreeValue(ctx, ab_fn);
    }

    if (rrIsArrayBufferOrView(ctx, body)) {
        const alloc = std.heap.c_allocator;
        if (bytes := webidlExtractBytes(ctx, body, alloc)) {
            defer unsafe { alloc.free(bytes); }
            const u8_val = unsafe { JS_NewUint8ArrayCopy(ctx, bytes.ptr, bytes.len) };
            return rrMakeResolvedPromise(ctx, u8_val);
        }
    }

    let len: usize = 0;
    const ptr = rrToStringSlice(ctx, body, &len);
    if (ptr == null) {
        const exc = JS_GetException(ctx);
        return rrMakeRejectedPromise(ctx, exc);
    }
    defer JS_FreeCString(ctx, ptr);
    const u8_val = unsafe { JS_NewUint8ArrayCopy(ctx, ptr.?, len) };
    return rrMakeResolvedPromise(ctx, u8_val);
}

// ---------------------------------------------------------------------------
// Shared Body Consumer Callbacks (.text, .json, .arrayBuffer, .blob, .formData)
// ---------------------------------------------------------------------------

@c fn rr_u8_to_text_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = func_data;
    if (argc < 1) return jsNewString(ctx, "");
    const u8_val = unsafe { argv[0] };
    let u8_len: usize = 0;
    const ptr = JS_GetUint8Array(ctx, &u8_len, u8_val);
    if (ptr == null || u8_len == 0) return jsNewString(ctx, "");
    let bytes = unsafe { ptr.?[0..u8_len] };
    // magic == 1 => strip UTF-8 BOM for Response.prototype.text
    if (magic == 1 && bytes.len >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
        bytes = bytes[3..];
    }
    return jsNewString(ctx, bytes);
}

@c fn rr_text_to_json_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let len: usize = 0;
    const ptr = rrToStringSlice(ctx, unsafe { argv[0] }, &len);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    return unsafe { JS_ParseJSON(ctx, ptr.?, len, "<json>") };
}

@c fn rr_u8_to_ab_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(""), 0) };
    const u8_val = unsafe { argv[0] };
    let u8_len: usize = 0;
    if (ptr := JS_GetUint8Array(ctx, &u8_len, u8_val)) {
        return unsafe { JS_NewArrayBufferCopy(ctx, ptr, u8_len) };
    }
    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(""), 0) };
}

// func_data = [headers_obj, raw_mime_str]
@c fn rr_u8_to_blob_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const headers_obj = unsafe { func_data[0] };
    const raw_mime = unsafe { func_data[1] };
    const u8_val = if (argc >= 1) unsafe { argv[0] } else unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const blob_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Blob") };
    defer JS_FreeValue(ctx, blob_ctor);

    const alloc = std.heap.c_allocator;
    const ct_hdr = rrExtractMimeFromHeaders(ctx, headers_obj, alloc);
    defer rrFreeSlice(alloc, ct_hdr);

    let mime_val = jsUndefined();
    if (ct_hdr.len > 0) {
        mime_val = jsNewString(ctx, ct_hdr);
    } else if (rrHeadersHas(ctx, headers_obj, "content-type")) {
        mime_val = JS_DupValue(ctx, raw_mime);
    } else {
        mime_val = jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, mime_val);

    const parts = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, parts, 0, JS_DupValue(ctx, u8_val));
    const opts = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, opts, "_rawType", JS_DupValue(ctx, mime_val)); }
    unsafe { * = JS_SetPropertyStr(ctx, opts, "type", JS_DupValue(ctx, mime_val)); }
    let bargs: [2]JSValue = [parts, opts];
    const blob = JS_CallConstructor(ctx, blob_ctor, 2, unsafe { @ptrCast(&bargs[0]) });
    JS_FreeValue(ctx, parts);
    JS_FreeValue(ctx, opts);
    return blob;
}

fn rrFindIgnoreCase(haystack: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (haystack.len < needle.len) return null;
    let i: usize = 0;
    const limit = haystack.len - needle.len;
    while (i <= limit) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) {
            return i;
        }
    }
    return null;
}

fn rrExtractQuotedParam(hdr: []const u8, param_name: []const u8): ([]const u8)? {
    if (idx := rrFindIgnoreCase(hdr, param_name)) {
        let pos = idx + param_name.len;
        if (pos >= hdr.len || hdr[pos] != '"') return null;
        pos += 1;
        const start = pos;
        while (pos < hdr.len && hdr[pos] != '"') : (pos += 1) {}
        if (pos < hdr.len) {
            return hdr[start..pos];
        }
    }
    return null;
}

fn rrParseFormDataFromBytes(ctx: *JSContext, bytes: []const u8, ct: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fd_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FormData") };
    defer JS_FreeValue(ctx, fd_ctor);
    if (!JS_IsFunction(ctx, fd_ctor)) {
        return webidlThrowTypeError(ctx, "FormData is not defined");
    }
    let empty_args: [0]JSValue = [];
    const fd = JS_CallConstructor(ctx, fd_ctor, 0, unsafe { @ptrCast(&empty_args) });
    if (jsIsException(fd)) return fd;

    if (rrFindIgnoreCase(ct, "application/x-www-form-urlencoded") != null) {
        const sp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URLSearchParams") };
        defer JS_FreeValue(ctx, sp_ctor);
        if (JS_IsFunction(ctx, sp_ctor)) {
            const body_str_val = jsNewString(ctx, bytes);
            let sargs: [1]JSValue = [body_str_val];
            const sp = JS_CallConstructor(ctx, sp_ctor, 1, unsafe { @ptrCast(&sargs[0]) });
            JS_FreeValue(ctx, body_str_val);
            if (!jsIsException(sp)) {
                defer JS_FreeValue(ctx, sp);
                const entries_fn = unsafe { JS_GetPropertyStr(ctx, sp, "entries") };
                const append_fn = unsafe { JS_GetPropertyStr(ctx, fd, "append") };
                if (JS_IsFunction(ctx, entries_fn) && JS_IsFunction(ctx, append_fn)) {
                    const it = JS_Call(ctx, entries_fn, sp, 0, unsafe { @ptrCast(&empty_args) });
                    if (!jsIsException(it)) {
                        const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
                        while (true) {
                            const step = JS_Call(ctx, next_fn, it, 0, unsafe { @ptrCast(&empty_args) });
                            if (jsIsException(step)) break;
                            const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                            const is_done = jsToBool(ctx, done_v);
                            JS_FreeValue(ctx, done_v);
                            if (is_done) {
                                JS_FreeValue(ctx, step);
                                break;
                            }
                            const pair = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                            const k = JS_GetPropertyUint32(ctx, pair, 0);
                            const v = JS_GetPropertyUint32(ctx, pair, 1);
                            let aargs: [2]JSValue = [k, v];
                            const ar = JS_Call(ctx, append_fn, fd, 2, unsafe { @ptrCast(&aargs[0]) });
                            JS_FreeValue(ctx, ar);
                            JS_FreeValue(ctx, k);
                            JS_FreeValue(ctx, v);
                            JS_FreeValue(ctx, pair);
                            JS_FreeValue(ctx, step);
                        }
                        JS_FreeValue(ctx, next_fn);
                        JS_FreeValue(ctx, it);
                    }
                }
                JS_FreeValue(ctx, entries_fn);
                JS_FreeValue(ctx, append_fn);
            }
        }
        return fd;
    }

    if (rrFindIgnoreCase(ct, "multipart/form-data") == null) {
        JS_FreeValue(ctx, fd);
        return webidlThrowTypeError(ctx, "Invalid MIME type for formData()");
    }

    let boundary: []const u8 = "";
    if (b_idx := rrFindIgnoreCase(ct, "boundary=")) {
        let pos = b_idx + 9;
        if (pos < ct.len && ct[pos] == '"') {
            pos += 1;
            const start = pos;
            while (pos < ct.len && ct[pos] != '"') : (pos += 1) {}
            if (pos < ct.len) boundary = ct[start..pos];
        } else {
            const start = pos;
            while (pos < ct.len && ct[pos] != ';' && ct[pos] != ' ' && ct[pos] != '\t' && ct[pos] != '\r' && ct[pos] != '\n') : (pos += 1) {}
            boundary = ct[start..pos];
        }
    } else if (bytes.len >= 2 && bytes[0] == '-' && bytes[1] == '-') {
        if (eol := std.mem.indexOfScalar(u8, bytes, '\n')) {
            if (eol > 2) {
                let b_end = eol;
                if (bytes[b_end - 1] == '\r') b_end -= 1;
                boundary = bytes[2..b_end];
            }
        }
    }

    if (boundary.len == 0) {
        JS_FreeValue(ctx, fd);
        return webidlThrowTypeError(ctx, "Invalid MIME type for formData()");
    }

    const alloc = std.heap.c_allocator;
    let delim_vec = OwnedBytes.init(alloc);
    delim_vec.appendSlice("--") catch {
        JS_FreeValue(ctx, fd);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    delim_vec.appendSlice(boundary) catch {
        JS_FreeValue(ctx, fd);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    const delim = delim_vec.asSlice();

    const first_idx = std.mem.indexOf(u8, bytes, delim);
    if (first_idx == null) {
        JS_FreeValue(ctx, fd);
        return webidlThrowTypeError(ctx, "Invalid multipart/form-data body");
    }

    const append_fn = unsafe { JS_GetPropertyStr(ctx, fd, "append") };
    defer JS_FreeValue(ctx, append_fn);
    const file_ctor = unsafe { JS_GetPropertyStr(ctx, global, "File") };
    defer JS_FreeValue(ctx, file_ctor);

    let saw_close = false;
    let cursor = first_idx.? + delim.len;
    while (cursor < bytes.len) {
        if (cursor + 2 <= bytes.len && bytes[cursor] == '-' && bytes[cursor + 1] == '-') {
            saw_close = true;
            break;
        }
        if (cursor + 2 <= bytes.len && bytes[cursor] == '\r' && bytes[cursor + 1] == '\n') {
            cursor += 2;
        } else if (bytes[cursor] == '\n') {
            cursor += 1;
        } else {
            JS_FreeValue(ctx, fd);
            return webidlThrowTypeError(ctx, "Invalid multipart/form-data body");
        }

        const next_delim_opt = std.mem.indexOfPos(u8, bytes, cursor, delim);
        if (next_delim_opt == null) {
            JS_FreeValue(ctx, fd);
            return webidlThrowTypeError(ctx, "Invalid multipart/form-data body");
        }
        const next_delim = next_delim_opt.?;
        const part = bytes[cursor..next_delim];
        cursor = next_delim + delim.len;

        let sep_idx: usize = 0;
        let sep_len: usize = 0;
        if (si := std.mem.indexOf(u8, part, "\r\n\r\n")) {
            sep_idx = si;
            sep_len = 4;
        } else if (si2 := std.mem.indexOf(u8, part, "\n\n")) {
            sep_idx = si2;
            sep_len = 2;
        } else {
            JS_FreeValue(ctx, fd);
            return webidlThrowTypeError(ctx, "Invalid multipart/form-data body");
        }

        const hdr_raw = part[0..sep_idx];
        let val = part[sep_idx + sep_len ..];
        if (val.len >= 2 && val[val.len - 2] == '\r' && val[val.len - 1] == '\n') {
            val = val[0 .. val.len - 2];
        } else if (val.len >= 1 && val[val.len - 1] == '\n') {
            val = val[0 .. val.len - 1];
        }

        const field_name = rrExtractQuotedParam(hdr_raw, "name=") ?? continue;
        const k_val = jsNewString(ctx, field_name);
        if (filename := rrExtractQuotedParam(hdr_raw, "filename=")) {
            if (JS_IsFunction(ctx, file_ctor)) {
                let ctype: []const u8 = "application/octet-stream";
                if (ct_idx := rrFindIgnoreCase(hdr_raw, "content-type:")) {
                    let ct_start = ct_idx + 13;
                    while (ct_start < hdr_raw.len && (hdr_raw[ct_start] == ' ' || hdr_raw[ct_start] == '\t')) : (ct_start += 1) {}
                    let ct_end = ct_start;
                    while (ct_end < hdr_raw.len && hdr_raw[ct_end] != '\r' && hdr_raw[ct_end] != '\n') : (ct_end += 1) {}
                    ctype = std.mem.trim(u8, hdr_raw[ct_start..ct_end], " \t");
                }
                const fparts = JS_NewArray(ctx);
                * = JS_SetPropertyUint32(ctx, fparts, 0, jsNewString(ctx, val));
                const fname_val = jsNewString(ctx, filename);
                const fopts = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, fopts, "type", jsNewString(ctx, ctype)); }
                let fargs: [3]JSValue = [fparts, fname_val, fopts];
                const file_obj = JS_CallConstructor(ctx, file_ctor, 3, unsafe { @ptrCast(&fargs[0]) });
                JS_FreeValue(ctx, fparts);
                JS_FreeValue(ctx, fname_val);
                JS_FreeValue(ctx, fopts);
                let aargs: [2]JSValue = [k_val, file_obj];
                const ar = JS_Call(ctx, append_fn, fd, 2, unsafe { @ptrCast(&aargs[0]) });
                JS_FreeValue(ctx, ar);
                JS_FreeValue(ctx, file_obj);
                JS_FreeValue(ctx, k_val);
                continue;
            }
        }
        const v_val = jsNewString(ctx, val);
        let aargs: [2]JSValue = [k_val, v_val];
        const ar = JS_Call(ctx, append_fn, fd, 2, unsafe { @ptrCast(&aargs[0]) });
        JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, k_val);
        JS_FreeValue(ctx, v_val);
    }

    if (!saw_close) {
        JS_FreeValue(ctx, fd);
        return webidlThrowTypeError(ctx, "Invalid multipart/form-data body");
    }
    return fd;
}

// func_data = [headers_obj, raw_mime_str]
@c fn rr_u8_to_form_data_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const headers_obj = unsafe { func_data[0] };
    const raw_mime = unsafe { func_data[1] };
    const u8_val = if (argc >= 1) unsafe { argv[0] } else unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) };
    let u8_len: usize = 0;
    const ptr = JS_GetUint8Array(ctx, &u8_len, u8_val);
    const bytes: []const u8 = if (ptr != null && u8_len > 0) unsafe { ptr.?[0..u8_len] } else "";

    let ct_slice: []const u8 = "";
    let ct_cstr: [*]const u8!? = null;
    let rm_cstr: [*]const u8!? = null;
    const ct_hdr = rrHeadersGet(ctx, headers_obj, "content-type");
    defer JS_FreeValue(ctx, ct_hdr);
    if (!jsIsNull(ct_hdr) && !jsIsUndefined(ct_hdr) && !jsIsException(ct_hdr)) {
        let len: usize = 0;
        ct_cstr = rrToStringSlice(ctx, ct_hdr, &len);
        if (ct_cstr != null) ct_slice = unsafe { ct_cstr.?[0..len] };
    } else if (raw_mime.tag == JS_TAG_STRING) {
        let len: usize = 0;
        rm_cstr = rrToStringSlice(ctx, raw_mime, &len);
        if (rm_cstr != null) ct_slice = unsafe { rm_cstr.?[0..len] };
    }
    defer if (ct_cstr != null) JS_FreeCString(ctx, ct_cstr);
    defer if (rm_cstr != null) JS_FreeCString(ctx, rm_cstr);

    return rrParseFormDataFromBytes(ctx, bytes, ct_slice);
}

struct RrFormDataCtOut {
    ct: []u8;
}

fn rrAppendNormalizedCRLF(buf: *OwnedBytes, s: []const u8) {
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\r') {
            * = buf.appendSlice("\r\n") catch {};
            if (i + 1 < s.len && s[i + 1] == '\n') {
                i += 2;
            } else {
                i += 1;
            }
        } else if (s[i] == '\n') {
            * = buf.appendSlice("\r\n") catch {};
            i += 1;
        } else {
            * = buf.appendByte(s[i]) catch {};
            i += 1;
        }
    }
}

fn rrAppendEscapedFdName(buf: *OwnedBytes, s: []const u8) {
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\r') {
            * = buf.appendSlice("%0D%0A") catch {};
            if (i + 1 < s.len && s[i + 1] == '\n') {
                i += 2;
            } else {
                i += 1;
            }
        } else if (s[i] == '\n') {
            * = buf.appendSlice("%0D%0A") catch {};
            i += 1;
        } else if (s[i] == '"') {
            * = buf.appendSlice("%22") catch {};
            i += 1;
        } else {
            * = buf.appendByte(s[i]) catch {};
            i += 1;
        }
    }
}

fn rrAppendEscapedFdFilename(buf: *OwnedBytes, s: []const u8) {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '\r') {
            * = buf.appendSlice("%0D") catch {};
        } else if (s[i] == '\n') {
            * = buf.appendSlice("%0A") catch {};
        } else if (s[i] == '"') {
            * = buf.appendSlice("%22") catch {};
        } else {
            * = buf.appendByte(s[i]) catch {};
        }
    }
}

fn rrSerializeFormDataBody(ctx: *JSContext, fd: JSValue, out_ct: *RrFormDataCtOut, alloc: std.mem.Allocator): JSValue {
    const boundary = "----CapSurfFormBoundary7MA4YWxkTrZu0gW";
    if (ct_s := std.fmt.allocPrint(alloc, "multipart/form-data; boundary={s}", .{boundary}) catch null) {
        out_ct.ct = ct_s;
    } else {
        out_ct.ct = rrAllocCopy(alloc, "");
    }

    let buf = OwnedBytes.init(alloc);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const file_ctor = unsafe { JS_GetPropertyStr(ctx, global, "File") };
    defer JS_FreeValue(ctx, file_ctor);
    const blob_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Blob") };
    defer JS_FreeValue(ctx, blob_ctor);

    const entries_fn = unsafe { JS_GetPropertyStr(ctx, fd, "entries") };
    defer JS_FreeValue(ctx, entries_fn);
    if (JS_IsFunction(ctx, entries_fn)) {
        let empty_args: [0]JSValue = [];
        const it = JS_Call(ctx, entries_fn, fd, 0, unsafe { @ptrCast(&empty_args) });
        if (!jsIsException(it)) {
            const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
            while (true) {
                const step = JS_Call(ctx, next_fn, it, 0, unsafe { @ptrCast(&empty_args) });
                if (jsIsException(step)) break;
                const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                const is_done = jsToBool(ctx, done_v);
                JS_FreeValue(ctx, done_v);
                if (is_done) {
                    JS_FreeValue(ctx, step);
                    break;
                }
                const pair = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                const k_val = JS_GetPropertyUint32(ctx, pair, 0);
                const v_val = JS_GetPropertyUint32(ctx, pair, 1);

                let k_len: usize = 0;
                const k_ptr = rrToStringSlice(ctx, k_val, &k_len);
                const k_str = if (k_ptr != null) unsafe { k_ptr.?[0..k_len] } else "";

                * = buf.appendSlice("--") catch {};
                * = buf.appendSlice(boundary) catch {};
                * = buf.appendSlice("\r\nContent-Disposition: form-data; name=\"") catch {};
                rrAppendEscapedFdName(&buf, k_str);
                * = buf.appendSlice("\"") catch {};

                const is_file = JS_IsFunction(ctx, file_ctor) && JS_IsInstanceOf(ctx, v_val, file_ctor) > 0;
                const is_blob = !is_file && JS_IsFunction(ctx, blob_ctor) && JS_IsInstanceOf(ctx, v_val, blob_ctor) > 0;
                if (is_file || is_blob) {
                    let fname: []const u8 = "blob";
                    let fn_ptr: [*]const u8!? = null;
                    if (is_file) {
                        const fn_val = unsafe { JS_GetPropertyStr(ctx, v_val, "name") };
                        if (!jsIsNull(fn_val) && !jsIsUndefined(fn_val)) {
                            let fn_len: usize = 0;
                            fn_ptr = rrToStringSlice(ctx, fn_val, &fn_len);
                            if (fn_ptr != null) fname = unsafe { fn_ptr.?[0..fn_len] };
                        }
                        JS_FreeValue(ctx, fn_val);
                    }
                    * = buf.appendSlice("; filename=\"") catch {};
                    rrAppendEscapedFdFilename(&buf, fname);
                    * = buf.appendSlice("\"\r\nContent-Type: ") catch {};
                    if (fn_ptr != null) JS_FreeCString(ctx, fn_ptr);

                    const btype_val = unsafe { JS_GetPropertyStr(ctx, v_val, "type") };
                    let bt_len: usize = 0;
                    const bt_ptr = rrToStringSlice(ctx, btype_val, &bt_len);
                    const btype = if (bt_ptr != null && bt_len > 0) unsafe { bt_ptr.?[0..bt_len] } else "application/octet-stream";
                    * = buf.appendSlice(btype) catch {};
                    * = buf.appendSlice("\r\n\r\n") catch {};
                    if (bt_ptr != null) JS_FreeCString(ctx, bt_ptr);
                    JS_FreeValue(ctx, btype_val);

                    const bbytes = unsafe { JS_GetPropertyStr(ctx, v_val, "_bytes") };
                    let bb_len: usize = 0;
                    if (bb_ptr := JS_GetUint8Array(ctx, &bb_len, bbytes)) {
                        if (bb_len > 0) * = buf.appendSlice(unsafe { bb_ptr[0..bb_len] }) catch {};
                    }
                    JS_FreeValue(ctx, bbytes);
                    * = buf.appendSlice("\r\n") catch {};
                } else {
                    * = buf.appendSlice("\r\n\r\n") catch {};
                    let v_len: usize = 0;
                    const v_ptr = rrToStringSlice(ctx, v_val, &v_len);
                    if (v_ptr != null) {
                        rrAppendNormalizedCRLF(&buf, unsafe { v_ptr.?[0..v_len] });
                        JS_FreeCString(ctx, v_ptr);
                    }
                    * = buf.appendSlice("\r\n") catch {};
                }

                if (k_ptr != null) JS_FreeCString(ctx, k_ptr);
                JS_FreeValue(ctx, k_val);
                JS_FreeValue(ctx, v_val);
                JS_FreeValue(ctx, pair);
                JS_FreeValue(ctx, step);
            }
            JS_FreeValue(ctx, next_fn);
            JS_FreeValue(ctx, it);
        }
    }

    * = buf.appendSlice("--") catch {};
    * = buf.appendSlice(boundary) catch {};
    * = buf.appendSlice("--\r\n") catch {};
    return unsafe { JS_NewUint8ArrayCopy(ctx, buf.items.ptr, buf.items.len) };
}

fn rrChainThen(ctx: *JSContext, prom: JSValue, on_ok: JSValue): JSValue {
    const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (!JS_IsFunction(ctx, then_fn)) {
        JS_FreeValue(ctx, prom);
        JS_FreeValue(ctx, on_ok);
        return jsUndefined();
    }
    let args: [1]JSValue = [on_ok];
    const res = JS_Call(ctx, then_fn, prom, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, prom);
    JS_FreeValue(ctx, on_ok);
    return res;
}

// ---------------------------------------------------------------------------
// Request GC Mark & Finalizer
// ---------------------------------------------------------------------------

@c fn qjs_request_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_request_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*RequestData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    rrFreeSlice(alloc, data.url);
    rrFreeSlice(alloc, data.method);
    rrFreeSlice(alloc, data.mode);
    rrFreeSlice(alloc, data.credentials);
    rrFreeSlice(alloc, data.cache);
    rrFreeSlice(alloc, data.redirect);
    rrFreeSlice(alloc, data.referrer_policy);
    rrFreeSlice(alloc, data.referrer);
    rrFreeSlice(alloc, data.destination);
    rrFreeSlice(alloc, data.integrity);
    rrFreeSlice(alloc, data.duplex);
    rrFreeSlice(alloc, data.raw_mime_type);
    rrFreeSlice(alloc, data.priority);
    JS_FreeValueRT(rt, data.headers_obj);
    JS_FreeValueRT(rt, data.body_val);
    JS_FreeValueRT(rt, data.body_stream);
    JS_FreeValueRT(rt, data.signal_obj);
    JS_FreeValueRT(rt, data.blob_obj);
    // QuickJS GC finalizer owns opaque RequestData.
    unsafe { alloc.destroy(data); }
}

@c fn qjs_request_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_request_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*RequestData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, data.headers_obj, mark_func);
    JS_MarkValue(rt, data.body_val, mark_func);
    JS_MarkValue(rt, data.body_stream, mark_func);
    JS_MarkValue(rt, data.signal_obj, mark_func);
    JS_MarkValue(rt, data.blob_obj, mark_func);
}

// ---------------------------------------------------------------------------
// Request Constructor & Methods
// ---------------------------------------------------------------------------

@c fn rr_signal_abort_listener_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const base_sig = unsafe { func_data[0] };
    const src_sig = unsafe { func_data[1] };
    const abort_fn = unsafe { JS_GetPropertyStr(ctx, base_sig, "_abort") };
    if (JS_IsFunction(ctx, abort_fn)) {
        const reason = unsafe { JS_GetPropertyStr(ctx, src_sig, "reason") };
        let args: [1]JSValue = [reason];
        const r = JS_Call(ctx, abort_fn, base_sig, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, reason);
    }
    JS_FreeValue(ctx, abort_fn);
    return jsUndefined();
}

@c fn qjs_request_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Request': 1 argument required, but only 0 present.");
    }
    const input = unsafe { argv[0] };
    const has_init = argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] });
    const init_obj = if (has_init) unsafe { argv[1] } else JS_NewObject(ctx);
    defer if (!has_init) JS_FreeValue(ctx, init_obj);

    const req_ptr_opt = JS_GetOpaque(input, g_request_class_id);
    const is_req = req_ptr_opt != null;

    if (rrHasProperty(ctx, init_obj, "window")) {
        const win_val = unsafe { JS_GetPropertyStr(ctx, init_obj, "window") };
        const bad_win = !jsIsUndefined(win_val) && !jsIsNull(win_val);
        JS_FreeValue(ctx, win_val);
        if (bad_win) {
            return webidlThrowTypeError(ctx, "Failed to construct 'Request': 'window' must be null.");
        }
    }

    const alloc = std.heap.c_allocator;

    // Resolve URL
    let raw_url_val = jsUndefined();
    if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        raw_url_val = jsNewString(ctx, inp_data.url);
    } else {
        raw_url_val = JS_DupValue(ctx, input);
    }
    defer JS_FreeValue(ctx, raw_url_val);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    const base_val = rrGetBaseUrl(ctx);
    defer JS_FreeValue(ctx, base_val);
    let uargs: [2]JSValue = [raw_url_val, base_val];
    const parsed_url = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&uargs[0]) });
    if (jsIsException(parsed_url)) return parsed_url;
    defer JS_FreeValue(ctx, parsed_url);

    const uname_val = unsafe { JS_GetPropertyStr(ctx, parsed_url, "username") };
    const upass_val = unsafe { JS_GetPropertyStr(ctx, parsed_url, "password") };
    let un_len: usize = 0;
    let up_len: usize = 0;
    const un_ptr = rrToStringSlice(ctx, uname_val, &un_len);
    const up_ptr = rrToStringSlice(ctx, upass_val, &up_len);
    const has_creds = (un_ptr != null && un_len > 0) || (up_ptr != null && up_len > 0);
    if (un_ptr != null) JS_FreeCString(ctx, un_ptr);
    if (up_ptr != null) JS_FreeCString(ctx, up_ptr);
    JS_FreeValue(ctx, uname_val);
    JS_FreeValue(ctx, upass_val);
    if (has_creds) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Request': Request cannot be constructed from a URL that includes credentials.");
    }

    const href_val = unsafe { JS_GetPropertyStr(ctx, parsed_url, "href") };
    defer JS_FreeValue(ctx, href_val);
    let href_len: usize = 0;
    const href_ptr = rrToStringSlice(ctx, href_val, &href_len);
    if (href_ptr == null) return jsException();
    const resolved_url = rrAllocCopy(alloc, unsafe { href_ptr.?[0..href_len] });
    JS_FreeCString(ctx, href_ptr);

    // Blob registry lookup
    let blob_obj = jsNull();
    if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        if (!jsIsUndefined(inp_data.blob_obj)) {
            blob_obj = JS_DupValue(ctx, inp_data.blob_obj);
        }
    } else if (std.mem.startsWith(u8, resolved_url, "blob:")) {
        const reg = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_blob_registry") };
        if (reg.tag == JS_TAG_OBJECT) {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, reg, "get") };
            if (JS_IsFunction(ctx, get_fn)) {
                let key_slice = resolved_url;
                if (hash_idx := std.mem.indexOfScalar(u8, resolved_url, '#')) {
                    key_slice = resolved_url[0..hash_idx];
                }
                const k_val = jsNewString(ctx, key_slice);
                let gargs: [1]JSValue = [k_val];
                const found = JS_Call(ctx, get_fn, reg, 1, unsafe { @ptrCast(&gargs[0]) });
                JS_FreeValue(ctx, k_val);
                if (!jsIsUndefined(found) && !jsIsNull(found) && !jsIsException(found)) {
                    blob_obj = found;
                } else {
                    JS_FreeValue(ctx, found);
                }
            }
            JS_FreeValue(ctx, get_fn);
        }
        JS_FreeValue(ctx, reg);
    }

    // Method
    let method_slice: []u8 = undefined;
    const init_method = unsafe { JS_GetPropertyStr(ctx, init_obj, "method") };
    if (!jsIsUndefined(init_method)) {
        let mlen: usize = 0;
        const mptr = rrToStringSlice(ctx, init_method, &mlen);
        JS_FreeValue(ctx, init_method);
        if (mptr == null) {
            rrFreeSlice(alloc, resolved_url);
            JS_FreeValue(ctx, blob_obj);
            return jsException();
        }
        method_slice = rrAllocCopy(alloc, unsafe { mptr.?[0..mlen] });
        JS_FreeCString(ctx, mptr);
    } else {
        JS_FreeValue(ctx, init_method);
        if (is_req) {
            const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
            method_slice = rrAllocCopy(alloc, inp_data.method);
        } else {
            method_slice = rrAllocCopy(alloc, "GET");
        }
    }

    if (!isHttpToken(method_slice)) {
        let mbuf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': '{s}' is not a valid HTTP method.", .{method_slice}) catch "Invalid HTTP method.";
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, msg);
    }

    const upper_m = rrAllocUpper(alloc, method_slice);
    if (std.mem.eql(u8, upper_m, "CONNECT") || std.mem.eql(u8, upper_m, "TRACE") || std.mem.eql(u8, upper_m, "TRACK")) {
        let mbuf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': '{s}' HTTP method is unsupported.", .{method_slice}) catch "Unsupported HTTP method.";
        rrFreeSlice(alloc, upper_m);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, msg);
    }
    if (std.mem.eql(u8, upper_m, "DELETE") || std.mem.eql(u8, upper_m, "GET") || std.mem.eql(u8, upper_m, "HEAD") || std.mem.eql(u8, upper_m, "OPTIONS") || std.mem.eql(u8, upper_m, "POST") || std.mem.eql(u8, upper_m, "PUT")) {
        rrFreeSlice(alloc, method_slice);
        method_slice = upper_m;
    } else {
        rrFreeSlice(alloc, upper_m);
    }

    // Mode
    let mode_slice: []u8 = undefined;
    const init_mode = unsafe { JS_GetPropertyStr(ctx, init_obj, "mode") };
    if (!jsIsUndefined(init_mode)) {
        let mlen: usize = 0;
        const mptr = rrToStringSlice(ctx, init_mode, &mlen);
        JS_FreeValue(ctx, init_mode);
        if (mptr == null) {
            rrFreeSlice(alloc, method_slice);
            rrFreeSlice(alloc, resolved_url);
            JS_FreeValue(ctx, blob_obj);
            return jsException();
        }
        mode_slice = rrAllocCopy(alloc, unsafe { mptr.?[0..mlen] });
        JS_FreeCString(ctx, mptr);
    } else {
        JS_FreeValue(ctx, init_mode);
        if (is_req) {
            const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
            mode_slice = rrAllocCopy(alloc, inp_data.mode);
        } else {
            mode_slice = rrAllocCopy(alloc, "cors");
        }
    }

    if (!std.mem.eql(u8, mode_slice, "cors") && !std.mem.eql(u8, mode_slice, "no-cors") && !std.mem.eql(u8, mode_slice, "same-origin")) {
        let mbuf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': The provided value '{s}' is not a valid enum value of type RequestMode.", .{mode_slice}) catch "Invalid RequestMode.";
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, msg);
    }
    if (std.mem.eql(u8, mode_slice, "no-cors") && !isSafelistMethod(method_slice)) {
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, "Failed to construct 'Request': no-cors mode only supports GET, HEAD, POST.");
    }

    // Headers
    const guard_str: []const u8 = if (std.mem.eql(u8, mode_slice, "no-cors")) "request-no-cors" else "request";
    const init_hdrs = unsafe { JS_GetPropertyStr(ctx, init_obj, "headers") };
    defer JS_FreeValue(ctx, init_hdrs);
    let hdr_src = jsUndefined();
    if (!jsIsUndefined(init_hdrs)) {
        hdr_src = JS_DupValue(ctx, init_hdrs);
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        hdr_src = JS_DupValue(ctx, inp_data.headers_obj);
    }
    const headers_obj = rrNewHeaders(ctx, hdr_src, guard_str);
    JS_FreeValue(ctx, hdr_src);
    if (jsIsException(headers_obj)) {
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return headers_obj;
    }

    // Body
    let body_val = jsNull();
    let pending_tee = jsNull();
    const init_body = unsafe { JS_GetPropertyStr(ctx, init_obj, "body") };
    const has_init_body = !jsIsUndefined(init_body);
    if (has_init_body) {
        if (!jsIsNull(init_body)) {
            body_val = JS_DupValue(ctx, init_body);
        }
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        if (!jsIsNull(inp_data.body_val) && !jsIsUndefined(inp_data.body_val)) {
            if (inp_data.body_used) {
                JS_FreeValue(ctx, init_body);
                JS_FreeValue(ctx, headers_obj);
                rrFreeSlice(alloc, mode_slice);
                rrFreeSlice(alloc, method_slice);
                rrFreeSlice(alloc, resolved_url);
                JS_FreeValue(ctx, blob_obj);
                return webidlThrowTypeError(ctx, "Failed to construct 'Request': Cannot construct a Request with a Request object that has already been used.");
            }
            const req_stream = if (!jsIsNull(inp_data.body_stream) && !jsIsUndefined(inp_data.body_stream)) inp_data.body_stream else if (rrIsReadableStreamLike(ctx, inp_data.body_val)) inp_data.body_val else jsNull();
            if (!jsIsNull(req_stream)) {
                if (rrIsStreamLockedOrDisturbed(ctx, req_stream, true)) {
                    JS_FreeValue(ctx, init_body);
                    JS_FreeValue(ctx, headers_obj);
                    rrFreeSlice(alloc, mode_slice);
                    rrFreeSlice(alloc, method_slice);
                    rrFreeSlice(alloc, resolved_url);
                    JS_FreeValue(ctx, blob_obj);
                    return webidlThrowTypeError(ctx, "Failed to construct 'Request': Cannot construct a Request with a locked ReadableStream body.");
                }
                pending_tee = JS_DupValue(ctx, req_stream);
                body_val = JS_DupValue(ctx, req_stream);
            } else {
                body_val = JS_DupValue(ctx, inp_data.body_val);
            }
        }
    }

    let body_stream = if (rrIsReadableStreamLike(ctx, body_val)) JS_DupValue(ctx, body_val) else jsNull();
    if (jsIsNull(pending_tee) && !jsIsNull(body_stream)) {
        if (rrIsStreamLockedOrDisturbed(ctx, body_stream, true)) {
            JS_FreeValue(ctx, init_body);
            JS_FreeValue(ctx, body_stream);
            JS_FreeValue(ctx, body_val);
            JS_FreeValue(ctx, headers_obj);
            rrFreeSlice(alloc, mode_slice);
            rrFreeSlice(alloc, method_slice);
            rrFreeSlice(alloc, resolved_url);
            JS_FreeValue(ctx, blob_obj);
            return webidlThrowTypeError(ctx, "Failed to construct 'Request': Cannot construct a Request with a locked or disturbed ReadableStream body.");
        }
    }

    // Duplex
    let duplex_slice: []u8 = undefined;
    const init_duplex = unsafe { JS_GetPropertyStr(ctx, init_obj, "duplex") };
    if (!jsIsUndefined(init_duplex)) {
        let dlen: usize = 0;
        const dptr = rrToStringSlice(ctx, init_duplex, &dlen);
        JS_FreeValue(ctx, init_duplex);
        if (dptr == null) {
            JS_FreeValue(ctx, init_body);
            JS_FreeValue(ctx, pending_tee);
            JS_FreeValue(ctx, body_stream);
            JS_FreeValue(ctx, body_val);
            JS_FreeValue(ctx, headers_obj);
            rrFreeSlice(alloc, mode_slice);
            rrFreeSlice(alloc, method_slice);
            rrFreeSlice(alloc, resolved_url);
            JS_FreeValue(ctx, blob_obj);
            return jsException();
        }
        duplex_slice = rrAllocCopy(alloc, unsafe { dptr.?[0..dlen] });
        JS_FreeCString(ctx, dptr);
        if (!std.mem.eql(u8, duplex_slice, "half")) {
            let mbuf: [256]u8 = undefined;
            const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': The provided value '{s}' is not a valid enum value of type RequestDuplex.", .{duplex_slice}) catch "Invalid RequestDuplex.";
            rrFreeSlice(alloc, duplex_slice);
            JS_FreeValue(ctx, init_body);
            JS_FreeValue(ctx, pending_tee);
            JS_FreeValue(ctx, body_stream);
            JS_FreeValue(ctx, body_val);
            JS_FreeValue(ctx, headers_obj);
            rrFreeSlice(alloc, mode_slice);
            rrFreeSlice(alloc, method_slice);
            rrFreeSlice(alloc, resolved_url);
            JS_FreeValue(ctx, blob_obj);
            return webidlThrowTypeError(ctx, msg);
        }
    } else {
        JS_FreeValue(ctx, init_duplex);
        if (is_req) {
            const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
            duplex_slice = rrAllocCopy(alloc, if (inp_data.duplex.len > 0) inp_data.duplex else "half");
        } else {
            duplex_slice = rrAllocCopy(alloc, "half");
        }
    }

    if (has_init_body && !jsIsNull(body_stream) && !std.mem.eql(u8, duplex_slice, "half")) {
        rrFreeSlice(alloc, duplex_slice);
        JS_FreeValue(ctx, init_body);
        JS_FreeValue(ctx, pending_tee);
        JS_FreeValue(ctx, body_stream);
        JS_FreeValue(ctx, body_val);
        JS_FreeValue(ctx, headers_obj);
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, "Failed to construct 'Request': The `duplex` member must be specified for a request with a streaming body");
    }

    if ((std.mem.eql(u8, method_slice, "GET") || std.mem.eql(u8, method_slice, "HEAD")) && !jsIsNull(body_val) && !jsIsUndefined(body_val)) {
        rrFreeSlice(alloc, duplex_slice);
        JS_FreeValue(ctx, init_body);
        JS_FreeValue(ctx, pending_tee);
        JS_FreeValue(ctx, body_stream);
        JS_FreeValue(ctx, body_val);
        JS_FreeValue(ctx, headers_obj);
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, "Failed to construct 'Request': Request with GET/HEAD method cannot have body.");
    }

    // Content-Type auto-setting for init.body
    if (has_init_body && !jsIsNull(init_body)) {
        if (init_body.tag == JS_TAG_STRING) {
            if (!rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", "text/plain;charset=UTF-8");
            }
        } else if (rrIsInstanceOfGlobal(ctx, init_body, "URLSearchParams")) {
            if (!rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", "application/x-www-form-urlencoded;charset=UTF-8");
            }
        } else if (rrIsInstanceOfGlobal(ctx, init_body, "Blob")) {
            const btype = unsafe { JS_GetPropertyStr(ctx, init_body, "type") };
            let bt_len: usize = 0;
            const bt_ptr = rrToStringSlice(ctx, btype, &bt_len);
            if (bt_ptr != null && bt_len > 0 && !rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", unsafe { bt_ptr.?[0..bt_len] });
            }
            if (bt_ptr != null) JS_FreeCString(ctx, bt_ptr);
            JS_FreeValue(ctx, btype);
        } else if (rrIsInstanceOfGlobal(ctx, init_body, "FormData")) {
            let ct_out = RrFormDataCtOut{ ct: g_empty_u8[0..0] };
            const ser_u8 = rrSerializeFormDataBody(ctx, init_body, &ct_out, alloc);
            JS_FreeValue(ctx, body_val);
            body_val = ser_u8;
            if (!rrHeadersHas(ctx, headers_obj, "content-type") && ct_out.ct.len > 0) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", ct_out.ct);
            }
            rrFreeSlice(alloc, ct_out.ct);
        } else if (!rrIsArrayBufferOrView(ctx, init_body) && !rrIsReadableStreamLike(ctx, init_body)) {
            let blen: usize = 0;
            const bptr = rrToStringSlice(ctx, init_body, &blen);
            if (bptr != null) {
                JS_FreeValue(ctx, body_val);
                body_val = jsNewString(ctx, unsafe { bptr.?[0..blen] });
                JS_FreeCString(ctx, bptr);
            }
            if (!rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", "text/plain;charset=UTF-8");
            }
        }
    }
    JS_FreeValue(ctx, init_body);

    const raw_mime_type = rrExtractMimeFromHeaders(ctx, headers_obj, alloc);

    // Keepalive
    let keepalive = false;
    const init_ka = unsafe { JS_GetPropertyStr(ctx, init_obj, "keepalive") };
    if (!jsIsUndefined(init_ka)) {
        keepalive = jsToBool(ctx, init_ka);
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        keepalive = inp_data.keepalive;
    }
    JS_FreeValue(ctx, init_ka);
    if (keepalive && !jsIsNull(body_stream)) {
        rrFreeSlice(alloc, raw_mime_type);
        rrFreeSlice(alloc, duplex_slice);
        JS_FreeValue(ctx, pending_tee);
        JS_FreeValue(ctx, body_stream);
        JS_FreeValue(ctx, body_val);
        JS_FreeValue(ctx, headers_obj);
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, "Failed to construct 'Request': Cannot construct a Request with keepalive and a ReadableStream body.");
    }

    // Priority
    let priority_slice: []u8 = undefined;
    const init_prio = unsafe { JS_GetPropertyStr(ctx, init_obj, "priority") };
    if (!jsIsUndefined(init_prio)) {
        let plen: usize = 0;
        const pptr = rrToStringSlice(ctx, init_prio, &plen);
        JS_FreeValue(ctx, init_prio);
        const ps = if (pptr != null) unsafe { pptr.?[0..plen] } else "";
        if (!std.mem.eql(u8, ps, "high") && !std.mem.eql(u8, ps, "low") && !std.mem.eql(u8, ps, "auto")) {
            let mbuf: [256]u8 = undefined;
            const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': Invalid priority '{s}'.", .{ps}) catch "Invalid priority.";
            if (pptr != null) JS_FreeCString(ctx, pptr);
            rrFreeSlice(alloc, raw_mime_type);
            rrFreeSlice(alloc, duplex_slice);
            JS_FreeValue(ctx, pending_tee);
            JS_FreeValue(ctx, body_stream);
            JS_FreeValue(ctx, body_val);
            JS_FreeValue(ctx, headers_obj);
            rrFreeSlice(alloc, mode_slice);
            rrFreeSlice(alloc, method_slice);
            rrFreeSlice(alloc, resolved_url);
            JS_FreeValue(ctx, blob_obj);
            return webidlThrowTypeError(ctx, msg);
        }
        priority_slice = rrAllocCopy(alloc, ps);
        if (pptr != null) JS_FreeCString(ctx, pptr);
    } else {
        JS_FreeValue(ctx, init_prio);
        if (is_req) {
            const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
            priority_slice = rrAllocCopy(alloc, if (inp_data.priority.len > 0) inp_data.priority else "auto");
        } else {
            priority_slice = rrAllocCopy(alloc, "auto");
        }
    }

    // Destination, Integrity, Navigation flags
    let dest_slice: []u8 = rrAllocCopy(alloc, "");
    let is_reload = false;
    let is_history = false;
    if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        rrFreeSlice(alloc, dest_slice);
        dest_slice = rrAllocCopy(alloc, inp_data.destination);
        is_reload = inp_data.is_reload_navigation;
        is_history = inp_data.is_history_navigation;
    }

    let integrity_slice: []u8 = undefined;
    const init_integ = unsafe { JS_GetPropertyStr(ctx, init_obj, "integrity") };
    if (!jsIsUndefined(init_integ)) {
        let ilen: usize = 0;
        const iptr = rrToStringSlice(ctx, init_integ, &ilen);
        integrity_slice = if (iptr != null) rrAllocCopy(alloc, unsafe { iptr.?[0..ilen] }) else rrAllocCopy(alloc, "");
        if (iptr != null) JS_FreeCString(ctx, iptr);
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        integrity_slice = rrAllocCopy(alloc, inp_data.integrity);
    } else {
        integrity_slice = rrAllocCopy(alloc, "");
    }
    JS_FreeValue(ctx, init_integ);

    // Credentials
    let cred_slice: []u8 = undefined;
    const init_cred = unsafe { JS_GetPropertyStr(ctx, init_obj, "credentials") };
    if (!jsIsUndefined(init_cred)) {
        let clen: usize = 0;
        const cptr = rrToStringSlice(ctx, init_cred, &clen);
        cred_slice = if (cptr != null) rrAllocCopy(alloc, unsafe { cptr.?[0..clen] }) else rrAllocCopy(alloc, "");
        if (cptr != null) JS_FreeCString(ctx, cptr);
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        cred_slice = rrAllocCopy(alloc, inp_data.credentials);
    } else {
        cred_slice = rrAllocCopy(alloc, "same-origin");
    }
    JS_FreeValue(ctx, init_cred);
    if (!std.mem.eql(u8, cred_slice, "omit") && !std.mem.eql(u8, cred_slice, "same-origin") && !std.mem.eql(u8, cred_slice, "include")) {
        let mbuf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': The provided value '{s}' is not a valid enum value of type RequestCredentials.", .{cred_slice}) catch "Invalid RequestCredentials.";
        rrFreeSlice(alloc, cred_slice);
        rrFreeSlice(alloc, integrity_slice);
        rrFreeSlice(alloc, dest_slice);
        rrFreeSlice(alloc, priority_slice);
        rrFreeSlice(alloc, raw_mime_type);
        rrFreeSlice(alloc, duplex_slice);
        JS_FreeValue(ctx, pending_tee);
        JS_FreeValue(ctx, body_stream);
        JS_FreeValue(ctx, body_val);
        JS_FreeValue(ctx, headers_obj);
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, msg);
    }

    // Cache
    let cache_slice: []u8 = undefined;
    const init_cache = unsafe { JS_GetPropertyStr(ctx, init_obj, "cache") };
    if (!jsIsUndefined(init_cache)) {
        let clen: usize = 0;
        const cptr = rrToStringSlice(ctx, init_cache, &clen);
        cache_slice = if (cptr != null) rrAllocCopy(alloc, unsafe { cptr.?[0..clen] }) else rrAllocCopy(alloc, "");
        if (cptr != null) JS_FreeCString(ctx, cptr);
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        cache_slice = rrAllocCopy(alloc, inp_data.cache);
    } else {
        cache_slice = rrAllocCopy(alloc, "default");
    }
    JS_FreeValue(ctx, init_cache);
    const valid_cache = std.mem.eql(u8, cache_slice, "default") || std.mem.eql(u8, cache_slice, "no-store") || std.mem.eql(u8, cache_slice, "reload") || std.mem.eql(u8, cache_slice, "no-cache") || std.mem.eql(u8, cache_slice, "force-cache") || std.mem.eql(u8, cache_slice, "only-if-cached");
    if (!valid_cache || (std.mem.eql(u8, cache_slice, "only-if-cached") && !std.mem.eql(u8, mode_slice, "same-origin"))) {
        let mbuf: [256]u8 = undefined;
        const msg = if (!valid_cache)
            std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': The provided value '{s}' is not a valid enum value of type RequestCache.", .{cache_slice}) catch "Invalid RequestCache."
        else
            std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': Cannot construct a Request with a cache mode of 'only-if-cached' and a mode of '{s}'", .{mode_slice}) catch "Invalid cache mode.";
        rrFreeSlice(alloc, cache_slice);
        rrFreeSlice(alloc, cred_slice);
        rrFreeSlice(alloc, integrity_slice);
        rrFreeSlice(alloc, dest_slice);
        rrFreeSlice(alloc, priority_slice);
        rrFreeSlice(alloc, raw_mime_type);
        rrFreeSlice(alloc, duplex_slice);
        JS_FreeValue(ctx, pending_tee);
        JS_FreeValue(ctx, body_stream);
        JS_FreeValue(ctx, body_val);
        JS_FreeValue(ctx, headers_obj);
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, msg);
    }

    // Redirect
    let redir_slice: []u8 = undefined;
    const init_redir = unsafe { JS_GetPropertyStr(ctx, init_obj, "redirect") };
    if (!jsIsUndefined(init_redir)) {
        let rlen: usize = 0;
        const rptr = rrToStringSlice(ctx, init_redir, &rlen);
        redir_slice = if (rptr != null) rrAllocCopy(alloc, unsafe { rptr.?[0..rlen] }) else rrAllocCopy(alloc, "");
        if (rptr != null) JS_FreeCString(ctx, rptr);
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        redir_slice = rrAllocCopy(alloc, inp_data.redirect);
    } else {
        redir_slice = rrAllocCopy(alloc, "follow");
    }
    JS_FreeValue(ctx, init_redir);
    if (!std.mem.eql(u8, redir_slice, "follow") && !std.mem.eql(u8, redir_slice, "error") && !std.mem.eql(u8, redir_slice, "manual")) {
        let mbuf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': The provided value '{s}' is not a valid enum value of type RequestRedirect.", .{redir_slice}) catch "Invalid RequestRedirect.";
        rrFreeSlice(alloc, redir_slice);
        rrFreeSlice(alloc, cache_slice);
        rrFreeSlice(alloc, cred_slice);
        rrFreeSlice(alloc, integrity_slice);
        rrFreeSlice(alloc, dest_slice);
        rrFreeSlice(alloc, priority_slice);
        rrFreeSlice(alloc, raw_mime_type);
        rrFreeSlice(alloc, duplex_slice);
        JS_FreeValue(ctx, pending_tee);
        JS_FreeValue(ctx, body_stream);
        JS_FreeValue(ctx, body_val);
        JS_FreeValue(ctx, headers_obj);
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, msg);
    }

    // ReferrerPolicy
    let rp_slice: []u8 = undefined;
    const init_rp = unsafe { JS_GetPropertyStr(ctx, init_obj, "referrerPolicy") };
    if (!jsIsUndefined(init_rp)) {
        let rlen: usize = 0;
        const rptr = rrToStringSlice(ctx, init_rp, &rlen);
        rp_slice = if (rptr != null) rrAllocCopy(alloc, unsafe { rptr.?[0..rlen] }) else rrAllocCopy(alloc, "");
        if (rptr != null) JS_FreeCString(ctx, rptr);
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        rp_slice = rrAllocCopy(alloc, inp_data.referrer_policy);
    } else {
        rp_slice = rrAllocCopy(alloc, "");
    }
    JS_FreeValue(ctx, init_rp);
    if (!rrIsValidReferrerPolicy(rp_slice)) {
        let mbuf: [256]u8 = undefined;
        const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Request': The provided value '{s}' is not a valid enum value of type ReferrerPolicy.", .{rp_slice}) catch "Invalid ReferrerPolicy.";
        rrFreeSlice(alloc, rp_slice);
        rrFreeSlice(alloc, redir_slice);
        rrFreeSlice(alloc, cache_slice);
        rrFreeSlice(alloc, cred_slice);
        rrFreeSlice(alloc, integrity_slice);
        rrFreeSlice(alloc, dest_slice);
        rrFreeSlice(alloc, priority_slice);
        rrFreeSlice(alloc, raw_mime_type);
        rrFreeSlice(alloc, duplex_slice);
        JS_FreeValue(ctx, pending_tee);
        JS_FreeValue(ctx, body_stream);
        JS_FreeValue(ctx, body_val);
        JS_FreeValue(ctx, headers_obj);
        rrFreeSlice(alloc, mode_slice);
        rrFreeSlice(alloc, method_slice);
        rrFreeSlice(alloc, resolved_url);
        JS_FreeValue(ctx, blob_obj);
        return webidlThrowTypeError(ctx, msg);
    }

    // Referrer
    let ref_slice: []u8 = undefined;
    const init_ref = unsafe { JS_GetPropertyStr(ctx, init_obj, "referrer") };
    if (!jsIsUndefined(init_ref)) {
        const r_opt = rrResolveRequestReferrer(ctx, init_ref, alloc);
        JS_FreeValue(ctx, init_ref);
        if (r_opt == null) {
            rrFreeSlice(alloc, rp_slice);
            rrFreeSlice(alloc, redir_slice);
            rrFreeSlice(alloc, cache_slice);
            rrFreeSlice(alloc, cred_slice);
            rrFreeSlice(alloc, integrity_slice);
            rrFreeSlice(alloc, dest_slice);
            rrFreeSlice(alloc, priority_slice);
            rrFreeSlice(alloc, raw_mime_type);
            rrFreeSlice(alloc, duplex_slice);
            JS_FreeValue(ctx, pending_tee);
            JS_FreeValue(ctx, body_stream);
            JS_FreeValue(ctx, body_val);
            JS_FreeValue(ctx, headers_obj);
            rrFreeSlice(alloc, mode_slice);
            rrFreeSlice(alloc, method_slice);
            rrFreeSlice(alloc, resolved_url);
            JS_FreeValue(ctx, blob_obj);
            return jsException();
        }
        ref_slice = r_opt.?;
    } else {
        JS_FreeValue(ctx, init_ref);
        if (is_req) {
            const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
            ref_slice = rrAllocCopy(alloc, inp_data.referrer);
        } else {
            ref_slice = rrAllocCopy(alloc, "about:client");
        }
    }

    // Signal
    let src_sig = jsNull();
    const has_sig = rrHasOwnProp(ctx, init_obj, "signal");
    if (has_sig) {
        const s_val = unsafe { JS_GetPropertyStr(ctx, init_obj, "signal") };
        if (!jsIsNull(s_val) && !jsIsUndefined(s_val)) {
            const as_ctor = unsafe { JS_GetPropertyStr(ctx, global, "AbortSignal") };
            const is_fn = JS_IsFunction(ctx, as_ctor);
            JS_FreeValue(ctx, as_ctor);
            if (is_fn && !rrIsInstanceOfGlobal(ctx, s_val, "AbortSignal")) {
                JS_FreeValue(ctx, s_val);
                rrFreeSlice(alloc, ref_slice);
                rrFreeSlice(alloc, rp_slice);
                rrFreeSlice(alloc, redir_slice);
                rrFreeSlice(alloc, cache_slice);
                rrFreeSlice(alloc, cred_slice);
                rrFreeSlice(alloc, integrity_slice);
                rrFreeSlice(alloc, dest_slice);
                rrFreeSlice(alloc, priority_slice);
                rrFreeSlice(alloc, raw_mime_type);
                rrFreeSlice(alloc, duplex_slice);
                JS_FreeValue(ctx, pending_tee);
                JS_FreeValue(ctx, body_stream);
                JS_FreeValue(ctx, body_val);
                JS_FreeValue(ctx, headers_obj);
                rrFreeSlice(alloc, mode_slice);
                rrFreeSlice(alloc, method_slice);
                rrFreeSlice(alloc, resolved_url);
                JS_FreeValue(ctx, blob_obj);
                return webidlThrowTypeError(ctx, "Failed to construct 'Request': Failed to read the 'signal' property from 'RequestInit': Failed to convert value to 'AbortSignal'.");
            }
            src_sig = s_val;
        } else {
            JS_FreeValue(ctx, s_val);
        }
    } else if (is_req) {
        const inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        if (!jsIsNull(inp_data.signal_obj) && !jsIsUndefined(inp_data.signal_obj)) {
            src_sig = JS_DupValue(ctx, inp_data.signal_obj);
        }
    }

    let base_sig = JS_NewObject(ctx);
    const ac_ctor = unsafe { JS_GetPropertyStr(ctx, global, "AbortController") };
    if (JS_IsFunction(ctx, ac_ctor)) {
        let empty_args: [0]JSValue = [];
        const ac = JS_CallConstructor(ctx, ac_ctor, 0, unsafe { @ptrCast(&empty_args) });
        if (!jsIsException(ac)) {
            JS_FreeValue(ctx, base_sig);
            base_sig = unsafe { JS_GetPropertyStr(ctx, ac, "signal") };
        }
        JS_FreeValue(ctx, ac);
    }
    JS_FreeValue(ctx, ac_ctor);

    if (!jsIsNull(src_sig)) {
        if (rrIsSignalAborted(ctx, src_sig)) {
            const abort_fn = unsafe { JS_GetPropertyStr(ctx, base_sig, "_abort") };
            if (JS_IsFunction(ctx, abort_fn)) {
                const reason = unsafe { JS_GetPropertyStr(ctx, src_sig, "reason") };
                let aargs: [1]JSValue = [reason];
                const r = JS_Call(ctx, abort_fn, base_sig, 1, unsafe { @ptrCast(&aargs[0]) });
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, reason);
            }
            JS_FreeValue(ctx, abort_fn);
        } else {
            const deps = unsafe { JS_GetPropertyStr(ctx, src_sig, "_dependents") };
            if (JS_IsArray(deps)) {
                const len_val = unsafe { JS_GetPropertyStr(ctx, deps, "length") };
                let lf: f64 = 0;
                * = JS_ToFloat64(ctx, &lf, len_val);
                JS_FreeValue(ctx, len_val);
                * = JS_SetPropertyUint32(ctx, deps, @intFromFloat(lf), JS_DupValue(ctx, base_sig));
            } else {
                const add_el = unsafe { JS_GetPropertyStr(ctx, src_sig, "addEventListener") };
                if (JS_IsFunction(ctx, add_el)) {
                    let cb_data: [2]JSValue = [base_sig, src_sig];
                    const lcb = unsafe { JS_NewCFunctionData2(ctx, rr_signal_abort_listener_cb, "onabort", 0, 0, 2, @ptrCast(&cb_data[0])) };
                    const ev_name = jsNewString(ctx, "abort");
                    let eargs: [2]JSValue = [ev_name, lcb];
                    const r = JS_Call(ctx, add_el, src_sig, 2, unsafe { @ptrCast(&eargs[0]) });
                    JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, ev_name);
                    JS_FreeValue(ctx, lcb);
                }
                JS_FreeValue(ctx, add_el);
            }
            JS_FreeValue(ctx, deps);
        }
        JS_FreeValue(ctx, src_sig);
    }

    // Tee pending stream now that validation succeeded
    if (!jsIsNull(pending_tee)) {
        const tee_fn = unsafe { JS_GetPropertyStr(ctx, pending_tee, "tee") };
        let empty_args: [0]JSValue = [];
        const teed = JS_Call(ctx, tee_fn, pending_tee, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, tee_fn);
        JS_FreeValue(ctx, pending_tee);
        if (!jsIsException(teed)) {
            const t0 = JS_GetPropertyUint32(ctx, teed, 0);
            const t1 = JS_GetPropertyUint32(ctx, teed, 1);
            let inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
            JS_FreeValue(ctx, inp_data.body_val);
            inp_data.body_val = t0;
            inp_data.body_used = true;
            JS_FreeValue(ctx, body_val);
            JS_FreeValue(ctx, body_stream);
            body_val = t1;
            body_stream = JS_DupValue(ctx, t1);
            JS_FreeValue(ctx, teed);
        }
    } else if (is_req) {
        let inp_data = unsafe { @as(*RequestData, @ptrCast(req_ptr_opt.?)) };
        if (!jsIsNull(inp_data.body_val) && !jsIsUndefined(inp_data.body_val)) {
            inp_data.body_used = true;
        }
    }

    // Opaque RequestData transferred to QuickJS GC finalizer.
    let data: *RequestData = undefined;
    unsafe {
        data = alloc.create(RequestData) catch {
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    data.* = RequestData{
        url: resolved_url,
        method: method_slice,
        mode: mode_slice,
        credentials: cred_slice,
        cache: cache_slice,
        redirect: redir_slice,
        referrer_policy: rp_slice,
        referrer: ref_slice,
        destination: dest_slice,
        integrity: integrity_slice,
        duplex: duplex_slice,
        raw_mime_type: raw_mime_type,
        keepalive: keepalive,
        is_reload_navigation: is_reload,
        is_history_navigation: is_history,
        body_used: false,
        priority: priority_slice,
        headers_obj: headers_obj,
        body_val: body_val,
        body_stream: body_stream,
        signal_obj: base_sig,
        blob_obj: blob_obj,
    };

    const obj = JS_NewObjectClass(ctx, g_request_class_id);
    if (jsIsException(obj)) {
        return obj;
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

// Request Getters
@c fn qjs_request_get_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.url);
}

@c fn qjs_request_get_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.method);
}

@c fn qjs_request_get_headers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.headers_obj);
}

@c fn qjs_request_get_signal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.signal_obj);
}

@c fn qjs_request_get_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.mode);
}

@c fn qjs_request_get_credentials(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.credentials);
}

@c fn qjs_request_get_cache(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.cache);
}

@c fn qjs_request_get_redirect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.redirect);
}

@c fn qjs_request_get_referrer_policy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.referrer_policy);
}

@c fn qjs_request_get_referrer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.referrer);
}

@c fn qjs_request_get_keepalive(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsBool(data.keepalive);
}

@c fn qjs_request_get_destination(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.destination);
}

@c fn qjs_request_get_integrity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.integrity);
}

@c fn qjs_request_get_is_reload_nav(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsBool(data.is_reload_navigation);
}

@c fn qjs_request_get_is_history_nav(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsBool(data.is_history_navigation);
}

@c fn qjs_request_get_duplex(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return jsNewString(ctx, if (data.duplex.len > 0) data.duplex else "half");
}

@c fn qjs_request_get_body(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    if (jsIsNull(data.body_val) || jsIsUndefined(data.body_val)) return jsNull();
    if (!jsIsNull(data.body_stream) && !jsIsUndefined(data.body_stream)) {
        return JS_DupValue(ctx, data.body_stream);
    }
    const stream = rrCreateBodyStream(ctx, data.body_val);
    if (jsIsNull(stream) || jsIsException(stream)) return stream;
    data.body_stream = stream;
    return JS_DupValue(ctx, stream);
}

@c fn qjs_request_get_body_used(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    const data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    if (data.body_used) return jsBool(true);
    if (!jsIsNull(data.body_stream) && rrIsStreamLockedOrDisturbed(ctx, data.body_stream, true)) {
        return jsBool(true);
    }
    return jsBool(false);
}

// Request Methods
fn requestConsumeBytes(ctx: *JSContext, data: *RequestData): JSValue {
    if (data.body_used || (!jsIsNull(data.body_stream) && rrIsStreamLockedOrDisturbed(ctx, data.body_stream, true))) {
        return rrMakeRejectedPromise(ctx, rrMakeTypeErrorVal(ctx, "Failed to execute on 'Request': body stream already read"));
    }
    if (jsIsNull(data.body_val) || jsIsUndefined(data.body_val)) {
        return rrMakeResolvedPromise(ctx, unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) });
    }
    data.body_used = true;
    return rrReadBodyAsUint8Array(ctx, data.body_val);
}

@c fn qjs_request_clone(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    if (data.body_used || (!jsIsNull(data.body_stream) && rrIsStreamLockedOrDisturbed(ctx, data.body_stream, false))) {
        return webidlThrowTypeError(ctx, "Failed to execute 'clone' on 'Request': Request body is already used");
    }

    let cloned_body = JS_DupValue(ctx, data.body_val);
    const stream = if (!jsIsNull(data.body_stream) && !jsIsUndefined(data.body_stream)) data.body_stream else if (rrIsReadableStreamLike(ctx, data.body_val)) data.body_val else jsNull();
    if (!jsIsNull(stream)) {
        const tee_fn = unsafe { JS_GetPropertyStr(ctx, stream, "tee") };
        let empty_args: [0]JSValue = [];
        const teed = JS_Call(ctx, tee_fn, stream, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, tee_fn);
        if (jsIsException(teed)) {
            JS_FreeValue(ctx, cloned_body);
            return teed;
        }
        const t0 = JS_GetPropertyUint32(ctx, teed, 0);
        const t1 = JS_GetPropertyUint32(ctx, teed, 1);
        JS_FreeValue(ctx, teed);
        JS_FreeValue(ctx, data.body_val);
        JS_FreeValue(ctx, data.body_stream);
        data.body_val = t0;
        data.body_stream = JS_DupValue(ctx, t0);
        JS_FreeValue(ctx, cloned_body);
        cloned_body = t1;
    }

    const alloc = std.heap.c_allocator;
    let cloned: *RequestData = undefined;
    unsafe {
        cloned = alloc.create(RequestData) catch {
            JS_FreeValue(ctx, cloned_body);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    const cloned_hdrs = rrNewHeaders(ctx, data.headers_obj, if (std.mem.eql(u8, data.mode, "no-cors")) "request-no-cors" else "request");
    if (jsIsException(cloned_hdrs)) {
        unsafe { alloc.destroy(cloned); }
        JS_FreeValue(ctx, cloned_body);
        return cloned_hdrs;
    }

    cloned.* = RequestData{
        url: rrAllocCopy(alloc, data.url),
        method: rrAllocCopy(alloc, data.method),
        mode: rrAllocCopy(alloc, data.mode),
        credentials: rrAllocCopy(alloc, data.credentials),
        cache: rrAllocCopy(alloc, data.cache),
        redirect: rrAllocCopy(alloc, data.redirect),
        referrer_policy: rrAllocCopy(alloc, data.referrer_policy),
        referrer: rrAllocCopy(alloc, data.referrer),
        destination: rrAllocCopy(alloc, data.destination),
        integrity: rrAllocCopy(alloc, data.integrity),
        duplex: rrAllocCopy(alloc, data.duplex),
        raw_mime_type: rrAllocCopy(alloc, data.raw_mime_type),
        keepalive: data.keepalive,
        is_reload_navigation: data.is_reload_navigation,
        is_history_navigation: data.is_history_navigation,
        body_used: false,
        priority: rrAllocCopy(alloc, data.priority),
        headers_obj: cloned_hdrs,
        body_val: cloned_body,
        body_stream: if (rrIsReadableStreamLike(ctx, cloned_body)) JS_DupValue(ctx, cloned_body) else jsNull(),
        signal_obj: JS_DupValue(ctx, data.signal_obj),
        blob_obj: JS_DupValue(ctx, data.blob_obj),
    };

    const obj = JS_NewObjectClass(ctx, g_request_class_id);
    if (jsIsException(obj)) return obj;
    * = JS_SetOpaque(obj, unsafe { @ptrCast(cloned) });
    return obj;
}

fn rrBodyTextStream(ctx: *JSContext, body_val: JSValue, existing_stream: JSValue, body_used: bool): JSValue {
    if (body_used) {
        return webidlThrowTypeError(ctx, "Failed to execute 'textStream': body stream already read");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let stream = jsNull();
    if (jsIsNull(body_val) || jsIsUndefined(body_val)) {
        const empty_u8 = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) };
        stream = rrCreateBodyStream(ctx, empty_u8);
        JS_FreeValue(ctx, empty_u8);
        if (jsIsException(stream)) return stream;
        if (jsIsNull(stream)) return webidlThrowTypeError(ctx, "ReadableStream is not defined");
    } else {
        if (!jsIsNull(existing_stream) && !jsIsUndefined(existing_stream)) {
            if (rrIsStreamLockedOrDisturbed(ctx, existing_stream, true)) {
                return webidlThrowTypeError(ctx, "Failed to execute 'textStream': body stream is locked or disturbed");
            }
            stream = JS_DupValue(ctx, existing_stream);
        } else {
            stream = rrCreateBodyStream(ctx, body_val);
            if (jsIsException(stream)) return stream;
            if (jsIsNull(stream)) return webidlThrowTypeError(ctx, "ReadableStream is not defined");
        }
    }

    const tds_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TextDecoderStream") };
    defer JS_FreeValue(ctx, tds_ctor);
    if (!JS_IsFunction(ctx, tds_ctor)) {
        JS_FreeValue(ctx, stream);
        return webidlThrowTypeError(ctx, "TextDecoderStream is not defined");
    }
    let empty_args: [0]JSValue = [];
    const tds = JS_CallConstructor(ctx, tds_ctor, 0, unsafe { @ptrCast(&empty_args) });
    if (jsIsException(tds)) {
        JS_FreeValue(ctx, stream);
        return tds;
    }
    defer JS_FreeValue(ctx, tds);

    const pipe_fn = unsafe { JS_GetPropertyStr(ctx, stream, "pipeThrough") };
    defer JS_FreeValue(ctx, pipe_fn);
    let pipe_args: [1]JSValue = [tds];
    const out = JS_Call(ctx, pipe_fn, stream, 1, unsafe { @ptrCast(&pipe_args[0]) });
    JS_FreeValue(ctx, stream);
    return out;
}

@c fn qjs_request_blob(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    const prom = requestConsumeBytes(ctx, data);
    const mime_val = jsNewString(ctx, data.raw_mime_type);
    let cb_data: [2]JSValue = [data.headers_obj, mime_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, rr_u8_to_blob_cb, "toBlob", 1, 0, 2, @ptrCast(&cb_data[0])) };
    JS_FreeValue(ctx, mime_val);
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_request_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    const prom = requestConsumeBytes(ctx, data);
    let empty_data: [0]JSValue = [];
    const cb = unsafe { JS_NewCFunctionData2(ctx, rr_u8_to_text_cb, "toText", 1, 0, 0, @ptrCast(&empty_data)) };
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_request_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const t_prom = qjs_request_text(ctx, this_val, argc, argv);
    if (jsIsException(t_prom)) return t_prom;
    const cb = unsafe { JS_NewCFunction2(ctx, rr_text_to_json_cb, "toJson", 1, 0, 0) };
    return rrChainThen(ctx, t_prom, cb);
}

@c fn qjs_request_array_buffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    const prom = requestConsumeBytes(ctx, data);
    const cb = unsafe { JS_NewCFunction2(ctx, rr_u8_to_ab_cb, "toAB", 1, 0, 0) };
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_request_bytes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return requestConsumeBytes(ctx, data);
}

@c fn qjs_request_form_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    const global = JS_GetGlobalObject(ctx);
    const fd_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FormData") };
    const has_fd = JS_IsFunction(ctx, fd_ctor);
    JS_FreeValue(ctx, fd_ctor);
    JS_FreeValue(ctx, global);
    if (!has_fd) {
        return rrMakeRejectedPromise(ctx, rrMakeTypeErrorVal(ctx, "FormData is not defined"));
    }
    const prom = requestConsumeBytes(ctx, data);
    const mime_val = jsNewString(ctx, data.raw_mime_type);
    let cb_data: [2]JSValue = [data.headers_obj, mime_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, rr_u8_to_form_data_cb, "toFormData", 1, 0, 2, @ptrCast(&cb_data[0])) };
    JS_FreeValue(ctx, mime_val);
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_request_text_stream(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_request_class_id) ?? return jsException();
    let data = unsafe { @as(*RequestData, @ptrCast(ptr)) };
    return rrBodyTextStream(ctx, data.body_val, data.body_stream, data.body_used);
}

// ---------------------------------------------------------------------------
// Response GC Mark & Finalizer
// ---------------------------------------------------------------------------

@c fn qjs_response_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_response_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    rrFreeSlice(alloc, data.status_text);
    rrFreeSlice(alloc, data.res_type);
    rrFreeSlice(alloc, data.url);
    rrFreeSlice(alloc, data.raw_mime_type);
    JS_FreeValueRT(rt, data.headers_obj);
    JS_FreeValueRT(rt, data.body_val);
    JS_FreeValueRT(rt, data.body_stream);
    JS_FreeValueRT(rt, data.signal_obj);
    // QuickJS GC finalizer owns opaque ResponseData.
    unsafe { alloc.destroy(data); }
}

@c fn qjs_response_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_response_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, data.headers_obj, mark_func);
    JS_MarkValue(rt, data.body_val, mark_func);
    JS_MarkValue(rt, data.body_stream, mark_func);
    JS_MarkValue(rt, data.signal_obj, mark_func);
}

// ---------------------------------------------------------------------------
// Response Constructor, Statics & Methods
// ---------------------------------------------------------------------------

fn rrValidateStatusText(ctx: *JSContext, st_val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let slen: usize = 0;
    const sptr = rrToStringSlice(ctx, st_val, &slen);
    if (sptr == null) return null;
    defer JS_FreeCString(ctx, sptr);
    const s = unsafe { sptr.?[0..slen] };
    // Validate no \0, \n, \r, or non-Latin1 (>255; in UTF-8 any byte >= 0x80 could be >255 if multi-byte)
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const b = s[i];
        if (b == 0 || b == 10 || b == 13) {
            * = webidlThrowTypeError(ctx, "Failed to construct 'Response': Invalid statusText");
            return null;
        }
        if (b >= 0xC0) {
            // Check UTF-8 codepoint > 255
            if (b >= 0xC4 || (b == 0xC3 && i + 1 < s.len && s[i + 1] > 0xBF)) {
                * = webidlThrowTypeError(ctx, "Failed to construct 'Response': Invalid statusText");
                return null;
            }
        }
    }
    return rrAllocCopy(alloc, s);
}

@c fn qjs_response_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const body_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const has_init = argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] });
    const init_obj = if (has_init) unsafe { argv[1] } else JS_NewObject(ctx);
    defer if (!has_init) JS_FreeValue(ctx, init_obj);

    const alloc = std.heap.c_allocator;

    // _allowAnyStatus
    let allow_any = false;
    if (rrHasOwnProp(ctx, init_obj, "_allowAnyStatus")) {
        const v = unsafe { JS_GetPropertyStr(ctx, init_obj, "_allowAnyStatus") };
        allow_any = jsToBool(ctx, v);
        JS_FreeValue(ctx, v);
    }

    // status
    let status: i32 = 200;
    if (rrHasOwnProp(ctx, init_obj, "status")) {
        const st_val = unsafe { JS_GetPropertyStr(ctx, init_obj, "status") };
        if (!jsIsUndefined(st_val)) {
            let sf: f64 = 0;
            if (JS_ToFloat64(ctx, &sf, st_val) < 0) {
                JS_FreeValue(ctx, st_val);
                return jsException();
            }
            if (!allow_any && (!std.math.isFinite(sf) || sf < 200.0 || sf > 599.0)) {
                JS_FreeValue(ctx, st_val);
                let mbuf: [256]u8 = undefined;
                const msg = std.fmt.bufPrint(&mbuf, "Failed to construct 'Response': The status provided ({d}) is outside the range [200, 599].", .{sf}) catch "Invalid status.";
                return webidlThrowRangeError(ctx, msg);
            }
            status = @intFromFloat(sf);
        }
        JS_FreeValue(ctx, st_val);
    }

    // statusText
    let status_text: []u8 = rrAllocCopy(alloc, "");
    if (rrHasOwnProp(ctx, init_obj, "statusText")) {
        const stx_val = unsafe { JS_GetPropertyStr(ctx, init_obj, "statusText") };
        if (!jsIsUndefined(stx_val)) {
            const stx_opt = rrValidateStatusText(ctx, stx_val, alloc);
            JS_FreeValue(ctx, stx_val);
            if (stx_opt == null) {
                rrFreeSlice(alloc, status_text);
                return jsException();
            }
            rrFreeSlice(alloc, status_text);
            status_text = stx_opt.?;
        } else {
            JS_FreeValue(ctx, stx_val);
        }
    }

    // Null body status check
    if ((status == 204 || status == 205 || status == 304) && !jsIsUndefined(body_arg) && !jsIsNull(body_arg)) {
        rrFreeSlice(alloc, status_text);
        return webidlThrowTypeError(ctx, "Failed to construct 'Response': Response with null body status cannot have body");
    }

    // type, url, redirected, signal
    let res_type: []u8 = rrAllocCopy(alloc, "default");
    if (rrHasOwnProp(ctx, init_obj, "type")) {
        const tv = unsafe { JS_GetPropertyStr(ctx, init_obj, "type") };
        if (!jsIsUndefined(tv)) {
            let tlen: usize = 0;
            const tptr = rrToStringSlice(ctx, tv, &tlen);
            if (tptr != null) {
                rrFreeSlice(alloc, res_type);
                res_type = rrAllocCopy(alloc, unsafe { tptr.?[0..tlen] });
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tv);
    }

    let url_slice: []u8 = rrAllocCopy(alloc, "");
    if (rrHasOwnProp(ctx, init_obj, "url")) {
        const uv = unsafe { JS_GetPropertyStr(ctx, init_obj, "url") };
        if (!jsIsUndefined(uv)) {
            let ulen: usize = 0;
            const uptr = rrToStringSlice(ctx, uv, &ulen);
            if (uptr != null) {
                rrFreeSlice(alloc, url_slice);
                url_slice = rrAllocCopy(alloc, unsafe { uptr.?[0..ulen] });
                JS_FreeCString(ctx, uptr);
            }
        }
        JS_FreeValue(ctx, uv);
    }

    let redirected = false;
    if (rrHasOwnProp(ctx, init_obj, "redirected")) {
        const rv = unsafe { JS_GetPropertyStr(ctx, init_obj, "redirected") };
        redirected = jsToBool(ctx, rv);
        JS_FreeValue(ctx, rv);
    }

    let signal_obj = jsNull();
    if (rrHasOwnProp(ctx, init_obj, "_signal")) {
        const sv = unsafe { JS_GetPropertyStr(ctx, init_obj, "_signal") };
        if (!jsIsUndefined(sv) && !jsIsNull(sv)) {
            signal_obj = sv;
        } else {
            JS_FreeValue(ctx, sv);
        }
    }

    // Headers
    let init_hdr_src = jsUndefined();
    if (rrHasOwnProp(ctx, init_obj, "headers")) {
        init_hdr_src = unsafe { JS_GetPropertyStr(ctx, init_obj, "headers") };
    }
    const headers_obj = rrNewHeaders(ctx, init_hdr_src, "response");
    JS_FreeValue(ctx, init_hdr_src);
    if (jsIsException(headers_obj)) {
        JS_FreeValue(ctx, signal_obj);
        rrFreeSlice(alloc, url_slice);
        rrFreeSlice(alloc, res_type);
        rrFreeSlice(alloc, status_text);
        return headers_obj;
    }

    // Body
    let body_val = jsNull();
    let body_stream = jsNull();
    if (!jsIsUndefined(body_arg) && !jsIsNull(body_arg)) {
        if (rrIsInstanceOfGlobal(ctx, body_arg, "URLSearchParams")) {
            let slen: usize = 0;
            const sptr = rrToStringSlice(ctx, body_arg, &slen);
            if (sptr != null) {
                body_val = jsNewString(ctx, unsafe { sptr.?[0..slen] });
                JS_FreeCString(ctx, sptr);
            }
            if (!rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", "application/x-www-form-urlencoded;charset=UTF-8");
            }
        } else if (rrIsInstanceOfGlobal(ctx, body_arg, "FormData")) {
            let ct_out = RrFormDataCtOut{ ct: g_empty_u8[0..0] };
            body_val = rrSerializeFormDataBody(ctx, body_arg, &ct_out, alloc);
            if (!rrHeadersHas(ctx, headers_obj, "content-type") && ct_out.ct.len > 0) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", ct_out.ct);
            }
            rrFreeSlice(alloc, ct_out.ct);
        } else if (rrIsInstanceOfGlobal(ctx, body_arg, "Blob")) {
            body_val = JS_DupValue(ctx, body_arg);
            const btype = unsafe { JS_GetPropertyStr(ctx, body_arg, "type") };
            let bt_len: usize = 0;
            const bt_ptr = rrToStringSlice(ctx, btype, &bt_len);
            if (bt_ptr != null && bt_len > 0 && !rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", unsafe { bt_ptr.?[0..bt_len] });
            }
            if (bt_ptr != null) JS_FreeCString(ctx, bt_ptr);
            JS_FreeValue(ctx, btype);
        } else if (body_arg.tag == JS_TAG_STRING) {
            body_val = JS_DupValue(ctx, body_arg);
            if (!rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", "text/plain;charset=UTF-8");
            }
        } else if (rrIsArrayBufferOrView(ctx, body_arg)) {
            if (bytes := webidlExtractBytes(ctx, body_arg, alloc)) {
                defer unsafe { alloc.free(bytes); }
                body_val = unsafe { JS_NewUint8ArrayCopy(ctx, bytes.ptr, bytes.len) };
            }
        } else if (rrIsReadableStreamLike(ctx, body_arg)) {
            if (rrIsStreamLockedOrDisturbed(ctx, body_arg, true)) {
                JS_FreeValue(ctx, headers_obj);
                JS_FreeValue(ctx, signal_obj);
                rrFreeSlice(alloc, url_slice);
                rrFreeSlice(alloc, res_type);
                rrFreeSlice(alloc, status_text);
                return webidlThrowTypeError(ctx, "Failed to construct 'Response': ReadableStream is locked or disturbed");
            }
            body_val = JS_DupValue(ctx, body_arg);
            body_stream = JS_DupValue(ctx, body_arg);
        } else {
            let slen: usize = 0;
            const sptr = rrToStringSlice(ctx, body_arg, &slen);
            if (sptr != null) {
                body_val = jsNewString(ctx, unsafe { sptr.?[0..slen] });
                JS_FreeCString(ctx, sptr);
            }
            if (!rrHeadersHas(ctx, headers_obj, "content-type")) {
                * = rrHeadersSet(ctx, headers_obj, "content-type", "text/plain;charset=UTF-8");
            }
        }
    }

    // _immutableHeaders
    const imm_val = unsafe { JS_GetPropertyStr(ctx, init_obj, "_immutableHeaders") };
    if (jsToBool(ctx, imm_val)) {
        unsafe { * = JS_SetPropertyStr(ctx, headers_obj, "_guard", jsNewString(ctx, "immutable")); }
    }
    JS_FreeValue(ctx, imm_val);

    const raw_mime_type = rrExtractMimeFromHeaders(ctx, headers_obj, alloc);

    // Opaque ResponseData transferred to QuickJS GC finalizer.
    let data: *ResponseData = undefined;
    unsafe {
        data = alloc.create(ResponseData) catch {
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    data.* = ResponseData{
        status: status,
        status_text: status_text,
        ok: status >= 200 && status < 300,
        res_type: res_type,
        url: url_slice,
        redirected: redirected,
        body_used: false,
        raw_mime_type: raw_mime_type,
        headers_obj: headers_obj,
        body_val: body_val,
        body_stream: body_stream,
        signal_obj: signal_obj,
    };

    const obj = JS_NewObjectClass(ctx, g_response_class_id);
    if (jsIsException(obj)) return obj;
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

// Response Statics
@c fn qjs_response_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const init = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init);
    const zero = jsInt(0);
    unsafe {
        * = JS_SetPropertyStr(ctx, init, "status", zero);
        * = JS_SetPropertyStr(ctx, init, "statusText", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, init, "type", jsNewString(ctx, "error"));
        * = JS_SetPropertyStr(ctx, init, "_allowAnyStatus", jsBool(true));
        * = JS_SetPropertyStr(ctx, init, "_immutableHeaders", jsBool(true));
    }
    let args: [2]JSValue = [jsNull(), init];
    return qjs_response_ctor(ctx, jsUndefined(), 2, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_response_redirect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'redirect' on 'Response': 1 argument required, but only 0 present.");
    }
    const url_arg = unsafe { argv[0] };
    let st: i32 = 302;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        let sf: f64 = 0;
        if (JS_ToFloat64(ctx, &sf, unsafe { argv[1] }) < 0) return jsException();
        if (!std.math.isFinite(sf)) {
            return webidlThrowRangeError(ctx, "Failed to execute 'redirect' on 'Response': Invalid status code");
        }
        st = @intFromFloat(sf);
    }
    if (st != 301 && st != 302 && st != 303 && st != 307 && st != 308) {
        return webidlThrowRangeError(ctx, "Failed to execute 'redirect' on 'Response': Invalid status code");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    const base_val = rrGetBaseUrl(ctx);
    defer JS_FreeValue(ctx, base_val);
    let uargs: [2]JSValue = [url_arg, base_val];
    const parsed = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&uargs[0]) });
    if (jsIsException(parsed)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Failed to execute 'redirect' on 'Response': Invalid URL");
    }
    const resolved = unsafe { JS_GetPropertyStr(ctx, parsed, "href") };
    JS_FreeValue(ctx, parsed);

    const hdrs = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, hdrs, "location", resolved); }

    const init = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init);
    const st_val = jsInt(st);
    unsafe {
        * = JS_SetPropertyStr(ctx, init, "status", st_val);
        * = JS_SetPropertyStr(ctx, init, "headers", hdrs);
        * = JS_SetPropertyStr(ctx, init, "_immutableHeaders", jsBool(true));
    }
    let args: [2]JSValue = [jsNull(), init];
    return qjs_response_ctor(ctx, jsUndefined(), 2, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_response_json_static(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const data_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const json_val = JS_JSONStringify(ctx, data_arg, jsUndefined(), jsUndefined());
    if (jsIsException(json_val)) return json_val;
    if (jsIsUndefined(json_val)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'json' on 'Response': The data is not JSON-serializable");
    }
    defer JS_FreeValue(ctx, json_val);

    const opts = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, opts);
    let init_hdrs = jsUndefined();
    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) {
        const init_arg = unsafe { argv[1] };
        const global = JS_GetGlobalObject(ctx);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        const assign_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "assign") };
        let aargs: [2]JSValue = [opts, init_arg];
        const ar = JS_Call(ctx, assign_fn, obj_ctor, 2, unsafe { @ptrCast(&aargs[0]) });
        JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, assign_fn);
        JS_FreeValue(ctx, obj_ctor);
        JS_FreeValue(ctx, global);
        init_hdrs = unsafe { JS_GetPropertyStr(ctx, opts, "headers") };
    }
    const hdrs = rrNewHeaders(ctx, init_hdrs, "");
    JS_FreeValue(ctx, init_hdrs);
    if (jsIsException(hdrs)) return hdrs;
    if (!rrHeadersHas(ctx, hdrs, "content-type")) {
        * = rrHeadersSet(ctx, hdrs, "content-type", "application/json");
    }
    unsafe { * = JS_SetPropertyStr(ctx, opts, "headers", hdrs); }

    let args: [2]JSValue = [json_val, opts];
    return qjs_response_ctor(ctx, jsUndefined(), 2, unsafe { @ptrCast(&args[0]) });
}

// Response Getters
@c fn qjs_response_get_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return jsInt(@as(i32, data.status));
}

@c fn qjs_response_get_status_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.status_text);
}

@c fn qjs_response_get_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return jsBool(data.ok);
}

@c fn qjs_response_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.res_type);
}

@c fn qjs_response_get_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.url);
}

@c fn qjs_response_get_redirected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return jsBool(data.redirected);
}

@c fn qjs_response_get_headers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.headers_obj);
}

@c fn qjs_response_get_body_used(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    const data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    if (data.body_used) return jsBool(true);
    if (!jsIsNull(data.body_stream) && rrIsStreamLockedOrDisturbed(ctx, data.body_stream, true)) {
        return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_response_get_body(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    if (jsIsNull(data.body_val) || jsIsUndefined(data.body_val)) return jsNull();
    if (!jsIsNull(data.body_stream) && !jsIsUndefined(data.body_stream)) {
        return JS_DupValue(ctx, data.body_stream);
    }
    const stream = rrCreateBodyStream(ctx, data.body_val);
    if (jsIsNull(stream) || jsIsException(stream)) return stream;
    data.body_stream = stream;
    return JS_DupValue(ctx, stream);
}

// Response Methods
fn responseConsumeBytes(ctx: *JSContext, data: *ResponseData): JSValue {
    if (rrIsSignalAborted(ctx, data.signal_obj)) {
        return rrMakeRejectedPromise(ctx, rrMakeAbortReason(ctx, data.signal_obj));
    }
    if (data.body_used || (!jsIsNull(data.body_stream) && rrIsStreamLockedOrDisturbed(ctx, data.body_stream, true))) {
        return rrMakeRejectedPromise(ctx, rrMakeTypeErrorVal(ctx, "Failed to execute on 'Response': body stream already read"));
    }
    if (jsIsNull(data.body_val) || jsIsUndefined(data.body_val)) {
        return rrMakeResolvedPromise(ctx, unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) });
    }
    if (jsIsNull(data.body_stream)) {
        const stream = rrCreateBodyStream(ctx, data.body_val);
        if (!jsIsNull(stream) && !jsIsException(stream)) {
            data.body_stream = stream;
        }
    }
    data.body_used = true;
    const target = if (!jsIsNull(data.body_stream)) data.body_stream else data.body_val;
    return rrReadBodyAsUint8Array(ctx, target);
}

@c fn qjs_response_clone(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    if (data.body_used || (!jsIsNull(data.body_stream) && rrIsStreamLockedOrDisturbed(ctx, data.body_stream, true))) {
        return webidlThrowTypeError(ctx, "Failed to execute 'clone' on 'Response': Response body is already used");
    }

    let cloned_body = JS_DupValue(ctx, data.body_val);
    const stream = if (!jsIsNull(data.body_stream) && !jsIsUndefined(data.body_stream)) data.body_stream else if (rrIsReadableStreamLike(ctx, data.body_val)) data.body_val else jsNull();
    if (!jsIsNull(stream)) {
        const tee_fn = unsafe { JS_GetPropertyStr(ctx, stream, "tee") };
        let empty_args: [0]JSValue = [];
        const teed = JS_Call(ctx, tee_fn, stream, 0, unsafe { @ptrCast(&empty_args) });
        JS_FreeValue(ctx, tee_fn);
        if (jsIsException(teed)) {
            JS_FreeValue(ctx, cloned_body);
            return teed;
        }
        const t0 = JS_GetPropertyUint32(ctx, teed, 0);
        const t1 = JS_GetPropertyUint32(ctx, teed, 1);
        JS_FreeValue(ctx, teed);
        JS_FreeValue(ctx, data.body_val);
        JS_FreeValue(ctx, data.body_stream);
        data.body_val = t0;
        data.body_stream = JS_DupValue(ctx, t0);
        JS_FreeValue(ctx, cloned_body);
        cloned_body = t1;
    }

    const guard_val = unsafe { JS_GetPropertyStr(ctx, data.headers_obj, "_guard") };
    let g_len: usize = 0;
    const g_ptr = rrToStringSlice(ctx, guard_val, &g_len);
    const guard_str = if (g_ptr != null) unsafe { g_ptr.?[0..g_len] } else "response";
    const cloned_hdrs = rrNewHeaders(ctx, data.headers_obj, guard_str);
    if (g_ptr != null) JS_FreeCString(ctx, g_ptr);
    JS_FreeValue(ctx, guard_val);
    if (jsIsException(cloned_hdrs)) {
        JS_FreeValue(ctx, cloned_body);
        return cloned_hdrs;
    }

    const alloc = std.heap.c_allocator;
    let cloned: *ResponseData = undefined;
    unsafe {
        cloned = alloc.create(ResponseData) catch {
            JS_FreeValue(ctx, cloned_hdrs);
            JS_FreeValue(ctx, cloned_body);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    cloned.* = ResponseData{
        status: data.status,
        status_text: rrAllocCopy(alloc, data.status_text),
        ok: data.ok,
        res_type: rrAllocCopy(alloc, data.res_type),
        url: rrAllocCopy(alloc, data.url),
        redirected: data.redirected,
        body_used: false,
        raw_mime_type: rrAllocCopy(alloc, data.raw_mime_type),
        headers_obj: cloned_hdrs,
        body_val: cloned_body,
        body_stream: if (rrIsReadableStreamLike(ctx, cloned_body)) JS_DupValue(ctx, cloned_body) else jsNull(),
        signal_obj: JS_DupValue(ctx, data.signal_obj),
    };

    const obj = JS_NewObjectClass(ctx, g_response_class_id);
    if (jsIsException(obj)) return obj;
    * = JS_SetOpaque(obj, unsafe { @ptrCast(cloned) });
    return obj;
}

@c fn qjs_response_blob(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    const prom = responseConsumeBytes(ctx, data);
    const mime_val = jsNewString(ctx, data.raw_mime_type);
    let cb_data: [2]JSValue = [data.headers_obj, mime_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, rr_u8_to_blob_cb, "toBlob", 1, 0, 2, @ptrCast(&cb_data[0])) };
    JS_FreeValue(ctx, mime_val);
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_response_bytes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return responseConsumeBytes(ctx, data);
}

@c fn qjs_response_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    const prom = responseConsumeBytes(ctx, data);
    let empty_data: [0]JSValue = [];
    const cb = unsafe { JS_NewCFunctionData2(ctx, rr_u8_to_text_cb, "toText", 1, 1, 0, @ptrCast(&empty_data)) };
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_response_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const t_prom = qjs_response_text(ctx, this_val, argc, argv);
    if (jsIsException(t_prom)) return t_prom;
    const cb = unsafe { JS_NewCFunction2(ctx, rr_text_to_json_cb, "toJson", 1, 0, 0) };
    return rrChainThen(ctx, t_prom, cb);
}

@c fn qjs_response_array_buffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    const prom = responseConsumeBytes(ctx, data);
    const cb = unsafe { JS_NewCFunction2(ctx, rr_u8_to_ab_cb, "toAB", 1, 0, 0) };
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_response_form_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return rrMakeRejectedPromise(ctx, JS_GetException(ctx));
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    if (rrIsSignalAborted(ctx, data.signal_obj)) {
        return rrMakeRejectedPromise(ctx, rrMakeAbortReason(ctx, data.signal_obj));
    }
    const global = JS_GetGlobalObject(ctx);
    const fd_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FormData") };
    const has_fd = JS_IsFunction(ctx, fd_ctor);
    JS_FreeValue(ctx, fd_ctor);
    JS_FreeValue(ctx, global);
    if (!has_fd) {
        return rrMakeRejectedPromise(ctx, rrMakeTypeErrorVal(ctx, "FormData is not defined"));
    }
    const prom = responseConsumeBytes(ctx, data);
    const mime_val = jsNewString(ctx, data.raw_mime_type);
    let cb_data: [2]JSValue = [data.headers_obj, mime_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, rr_u8_to_form_data_cb, "toFormData", 1, 0, 2, @ptrCast(&cb_data[0])) };
    JS_FreeValue(ctx, mime_val);
    return rrChainThen(ctx, prom, cb);
}

@c fn qjs_response_text_stream(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_response_class_id) ?? return jsException();
    let data = unsafe { @as(*ResponseData, @ptrCast(ptr)) };
    return rrBodyTextStream(ctx, data.body_val, data.body_stream, data.body_used);
}

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------

pub fn rrRequestGetBodyBytes(ctx: *JSContext, req_obj: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const ptr = JS_GetOpaque(req_obj, g_request_class_id);
    if (ptr == null) return null;
    const data = unsafe { @as(*RequestData, @ptrCast(ptr.?)) };
    if (jsIsNull(data.body_val) || jsIsUndefined(data.body_val)) return null;
    if (data.body_val.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const cstr = JS_ToCStringLen2(ctx, &len, data.body_val, 0);
        if (cstr == null) return null;
        defer JS_FreeCString(ctx, cstr);
        let out = OwnedBytes.fromSlice(alloc, unsafe { cstr.?[0..len] }) catch return null;
        let empty_bytes: [0]u8 = [];
    const owned = out.toOwnedSlice() catch return empty_bytes[0..0];
    return owned;
    }
    if (bytes := webidlExtractBytes(ctx, data.body_val, alloc)) {
        return bytes;
    }
    return null;
}

pub fn registerRequestResponseClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    * = headersGetClassId();

    // 1. Request
    if (g_request_class_id == 0) * = JS_NewClassID(rt, &g_request_class_id);
    let req_def = JSClassDef{
        class_name: "Request",
        finalizer: qjs_request_finalizer,
        gc_mark: qjs_request_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_request_class_id, &req_def);
    webidlRegisterDescriptor(g_request_class_id, 0, "Request");
    const req_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, req_proto, "url", qjs_request_get_url, null);
    webidlDefineGetterSetter(ctx, req_proto, "method", qjs_request_get_method, null);
    webidlDefineGetterSetter(ctx, req_proto, "headers", qjs_request_get_headers, null);
    webidlDefineGetterSetter(ctx, req_proto, "signal", qjs_request_get_signal, null);
    webidlDefineGetterSetter(ctx, req_proto, "mode", qjs_request_get_mode, null);
    webidlDefineGetterSetter(ctx, req_proto, "credentials", qjs_request_get_credentials, null);
    webidlDefineGetterSetter(ctx, req_proto, "cache", qjs_request_get_cache, null);
    webidlDefineGetterSetter(ctx, req_proto, "redirect", qjs_request_get_redirect, null);
    webidlDefineGetterSetter(ctx, req_proto, "referrerPolicy", qjs_request_get_referrer_policy, null);
    webidlDefineGetterSetter(ctx, req_proto, "referrer", qjs_request_get_referrer, null);
    webidlDefineGetterSetter(ctx, req_proto, "keepalive", qjs_request_get_keepalive, null);
    webidlDefineGetterSetter(ctx, req_proto, "destination", qjs_request_get_destination, null);
    webidlDefineGetterSetter(ctx, req_proto, "integrity", qjs_request_get_integrity, null);
    webidlDefineGetterSetter(ctx, req_proto, "isReloadNavigation", qjs_request_get_is_reload_nav, null);
    webidlDefineGetterSetter(ctx, req_proto, "isHistoryNavigation", qjs_request_get_is_history_nav, null);
    webidlDefineGetterSetter(ctx, req_proto, "duplex", qjs_request_get_duplex, null);
    webidlDefineGetterSetter(ctx, req_proto, "body", qjs_request_get_body, null);
    webidlDefineGetterSetter(ctx, req_proto, "bodyUsed", qjs_request_get_body_used, null);
    webidlDefineMethod(ctx, req_proto, "clone", qjs_request_clone, 0);
    webidlDefineMethod(ctx, req_proto, "blob", qjs_request_blob, 0);
    webidlDefineMethod(ctx, req_proto, "text", qjs_request_text, 0);
    webidlDefineMethod(ctx, req_proto, "json", qjs_request_json, 0);
    webidlDefineMethod(ctx, req_proto, "arrayBuffer", qjs_request_array_buffer, 0);
    webidlDefineMethod(ctx, req_proto, "bytes", qjs_request_bytes, 0);
    webidlDefineMethod(ctx, req_proto, "formData", qjs_request_form_data, 0);
    webidlDefineMethod(ctx, req_proto, "textStream", qjs_request_text_stream, 0);
    webidlDefineToStringTag(ctx, req_proto, "Request");
    JS_SetClassProto(ctx, g_request_class_id, JS_DupValue(ctx, req_proto));
    const req_ctor = unsafe { JS_NewCFunction2(ctx, qjs_request_ctor, "Request", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, req_ctor, req_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Request", req_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, req_proto);

    // 2. Response
    if (g_response_class_id == 0) * = JS_NewClassID(rt, &g_response_class_id);
    let res_def = JSClassDef{
        class_name: "Response",
        finalizer: qjs_response_finalizer,
        gc_mark: qjs_response_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_response_class_id, &res_def);
    webidlRegisterDescriptor(g_response_class_id, 0, "Response");
    const res_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, res_proto, "status", qjs_response_get_status, null);
    webidlDefineGetterSetter(ctx, res_proto, "statusText", qjs_response_get_status_text, null);
    webidlDefineGetterSetter(ctx, res_proto, "ok", qjs_response_get_ok, null);
    webidlDefineGetterSetter(ctx, res_proto, "type", qjs_response_get_type, null);
    webidlDefineGetterSetter(ctx, res_proto, "url", qjs_response_get_url, null);
    webidlDefineGetterSetter(ctx, res_proto, "redirected", qjs_response_get_redirected, null);
    webidlDefineGetterSetter(ctx, res_proto, "headers", qjs_response_get_headers, null);
    webidlDefineGetterSetter(ctx, res_proto, "bodyUsed", qjs_response_get_body_used, null);
    webidlDefineGetterSetter(ctx, res_proto, "body", qjs_response_get_body, null);
    webidlDefineMethod(ctx, res_proto, "clone", qjs_response_clone, 0);
    webidlDefineMethod(ctx, res_proto, "blob", qjs_response_blob, 0);
    webidlDefineMethod(ctx, res_proto, "bytes", qjs_response_bytes, 0);
    webidlDefineMethod(ctx, res_proto, "text", qjs_response_text, 0);
    webidlDefineMethod(ctx, res_proto, "json", qjs_response_json, 0);
    webidlDefineMethod(ctx, res_proto, "arrayBuffer", qjs_response_array_buffer, 0);
    webidlDefineMethod(ctx, res_proto, "formData", qjs_response_form_data, 0);
    webidlDefineMethod(ctx, res_proto, "textStream", qjs_response_text_stream, 0);
    webidlDefineToStringTag(ctx, res_proto, "Response");
    JS_SetClassProto(ctx, g_response_class_id, JS_DupValue(ctx, res_proto));
    const res_ctor = unsafe { JS_NewCFunction2(ctx, qjs_response_ctor, "Response", 0, JS_CFUNC_constructor, 0) };
    webidlDefineMethod(ctx, res_ctor, "error", qjs_response_error, 0);
    webidlDefineMethod(ctx, res_ctor, "redirect", qjs_response_redirect, 1);
    webidlDefineMethod(ctx, res_ctor, "json", qjs_response_json_static, 1);
    * = JS_SetConstructor(ctx, res_ctor, res_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Response", res_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, res_proto);
}
