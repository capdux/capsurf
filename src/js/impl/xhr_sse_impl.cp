// src/js/impl/xhr_sse_impl.cp
// Native CP implementation for XMLHttpRequestEventTarget, XMLHttpRequestUpload,
// XMLHttpRequest, and EventSource.

import {
    lookupEncodingLabel,
    EncodingLabel,
} from "cap:encoding";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    isValidHeaderName,
    isValidHeaderValue,
    stripHttpWhitespace,
} from "../../net/headers_parser.cp";
import {
    isForbiddenRequestHeader,
    isForbiddenResponseHeader,
} from "../../net/forbidden_headers.cp";
import {
    isCorsExposedHeaderName,
} from "../../net/cors.cp";
import {
    isCrossOrigin,
} from "../../net/redirect_walk.cp";
import {
    ParsedEvent,
    EventStreamParser,
} from "../../net/sse_parser.cp";
import {
    encodeBlobToPayloadJS,
} from "./blob_file_impl.cp";
import { recordResourceTimingForWindowTao, recordResourceTimingForWindowTaoStatus, recordResourceTimingForWindowTaoStatusRedirect } from "./performance_impl.cp";
import { ttSetBypassDomParser } from "./trusted_types_impl.cp";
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
    JS_GetRuntime,
    JS_PromiseState,
    JS_PromiseResult,
    JS_ExecutePendingJob,
    JS_NewObject,
    JS_NewArray,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JSPropertyEnum,
    JS_AtomToCStringLen,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_NewArrayBufferCopy,
    JS_NewUint8ArrayCopy,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_ParseJSON,
    JS_JSONStringify,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_GetException,
    JS_Throw,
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
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
}

const JS_GPN_STRING_MASK: i32 = 1;
const JS_GPN_ENUM_ONLY: i32 = 16;

pub let g_xhr_event_target_class_id: u32 = 0;
pub let g_xhr_upload_class_id: u32 = 0;
pub let g_xhr_class_id: u32 = 0;
pub let g_eventsource_class_id: u32 = 0;

const XHR_UNSENT: i32 = 0;
const XHR_OPENED: i32 = 1;
const XHR_HEADERS_RECEIVED: i32 = 2;
const XHR_LOADING: i32 = 3;
const XHR_DONE: i32 = 4;

const ES_CONNECTING: i32 = 0;
const ES_OPEN: i32 = 1;
const ES_CLOSED: i32 = 2;

const XHR_HANDLER_NAMES: [8][]const u8 = [
    "loadstart",
    "progress",
    "abort",
    "error",
    "load",
    "timeout",
    "loadend",
    "readystatechange",
];

struct XhrHeaderKV {
    name: []u8,
    value: []u8,
}

struct XhrEventTargetData {
    handlers: [7]JSValue,
}

struct XhrUploadData {
    handlers: [7]JSValue,
}

struct XhrData {
    handlers: [8]JSValue,
    ready_state: u32,
    status: u32,
    status_text: []u8,
    response_url: []u8,
    response_type: []u8,
    response_text: []u8,
    response_val: JSValue,
    response_xml: JSValue,
    timeout_ms: u32,
    with_credentials: bool,
    method: []u8,
    url: []u8,
    async_flag: bool,
    aborted: bool,
    sent_flag: bool,
    override_mime: []u8,
    req_headers: ManagedVec<XhrHeaderKV>,
    resp_headers: ManagedVec<XhrHeaderKV>,
    upload_obj: JSValue,
    send_gen: u32,
    timeout_timer_id: i32,
}

struct EventSourceData {
    url: []u8,
    origin: []u8,
    with_credentials: bool,
    ready_state: u32,
    closed: bool,
    last_event_id: []u8,
    retry_ms: u32,
    reconnect_count: u32,
    onopen: JSValue,
    onmessage: JSValue,
    onerror: JSValue,
}

// ---------------------------------------------------------------------------
// Generic Helpers
// ---------------------------------------------------------------------------

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return jsNewString(ctx, "");
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn dupSlice(s: []const u8): []u8 {
    let ob = OwnedBytes.fromSlice(std.heap.c_allocator, s) catch return "";
    defer ob.deinit();
    return ob.toOwnedSlice() catch return "";
}

fn freeSlice(s: []u8) {
    if (s.len > 0) {
        // Frees heap string slice owned by XHR/SSE opaque state.
        unsafe { std.heap.c_allocator.free(s); }
    }
}

fn jsValToOwnedSlice(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    let ob = OwnedBytes.fromSlice(std.heap.c_allocator, unsafe { cstr.?[0..len] }) catch return null;
    defer ob.deinit();
    return ob.toOwnedSlice() catch return null;
}

fn asciiLowerSlice(s: []const u8): []u8 {
    let ob = OwnedBytes.init(std.heap.c_allocator);
    defer ob.deinit();
    ob.reserve(s.len) catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        ob.appendByte(std.ascii.toLower(s[i])) catch return "";
    }
    return ob.toOwnedSlice() catch return "";
}

fn throwDOMException(ctx: *JSContext, msg: []const u8, name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (!jsIsUndefined(ctor) && !jsIsException(ctor)) {
        const msg_val = newJsStr(ctx, msg);
        const name_val = newJsStr(ctx, name);
        let args: [2]JSValue = [msg_val, name_val];
        const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, msg_val);
        JS_FreeValue(ctx, name_val);
        if (!jsIsException(err_obj)) {
            return JS_Throw(ctx, err_obj);
        }
        clearPendingException(ctx);
    }
    return webidlThrowTypeError(ctx, msg);
}

fn createEventObj(ctx: *JSContext, evt_type: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ctor);
    if (!jsIsUndefined(ctor) && !jsIsException(ctor)) {
        const type_val = newJsStr(ctx, evt_type);
        let args: [1]JSValue = [type_val];
        const evt = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args)) };
        JS_FreeValue(ctx, type_val);
        if (!jsIsException(evt)) {
            return evt;
        }
        clearPendingException(ctx);
    }
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "type", newJsStr(ctx, evt_type)); }
    return obj;
}

fn createMessageEventObj(ctx: *JSContext, evt_type: []const u8, payload: []const u8, origin: []const u8, last_id: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "data", newJsStr(ctx, payload));
        * = JS_SetPropertyStr(ctx, init_obj, "origin", newJsStr(ctx, origin));
        * = JS_SetPropertyStr(ctx, init_obj, "lastEventId", newJsStr(ctx, last_id));
    }

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "MessageEvent") };
    defer JS_FreeValue(ctx, ctor);
    if (!jsIsUndefined(ctor) && !jsIsException(ctor)) {
        const type_val = newJsStr(ctx, evt_type);
        let args: [2]JSValue = [type_val, init_obj];
        const evt = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, type_val);
        JS_FreeValue(ctx, init_obj);
        if (!jsIsException(evt)) {
            return evt;
        }
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, init_obj);
    }

    const fallback = createEventObj(ctx, evt_type);
    unsafe {
        * = JS_SetPropertyStr(ctx, fallback, "data", newJsStr(ctx, payload));
        * = JS_SetPropertyStr(ctx, fallback, "origin", newJsStr(ctx, origin));
        * = JS_SetPropertyStr(ctx, fallback, "lastEventId", newJsStr(ctx, last_id));
    }
    return fallback;
}

fn syncEventHandlerSlot(ctx: *JSContext, target: JSValue, evt_type: []const u8, handler: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const evt_str = newJsStr(ctx, evt_type);
        let args: [3]JSValue = [target, evt_str, handler];
        const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, evt_str);
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn dispatchTargetEvent(ctx: *JSContext, target: JSValue, evt: JSValue, inline_handler: JSValue) {
    unsafe {
        * = JS_SetPropertyStr(ctx, evt, "target", JS_DupValue(ctx, target));
        * = JS_SetPropertyStr(ctx, evt, "currentTarget", JS_DupValue(ctx, target));
    }
    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, dispatch_fn);
    if (JS_IsFunction(ctx, dispatch_fn)) {
        let d_args: [1]JSValue = [evt];
        const dr = unsafe { JS_Call(ctx, dispatch_fn, target, 1, @ptrCast(&d_args)) };
        if (jsIsException(dr)) clearPendingException(ctx) else JS_FreeValue(ctx, dr);
    } else if (JS_IsFunction(ctx, inline_handler)) {
        let h_args: [1]JSValue = [evt];
        const hr = unsafe { JS_Call(ctx, inline_handler, target, 1, @ptrCast(&h_args)) };
        if (jsIsException(hr)) clearPendingException(ctx) else JS_FreeValue(ctx, hr);
    }
}

fn getBaseLocationHrefFor(ctx: *JSContext, target_win: JSValue): JSValue {
    const win_obj = if (target_win.tag == JS_TAG_OBJECT) JS_DupValue(ctx, target_win) else JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, win_obj);
    const loc = unsafe { JS_GetPropertyStr(ctx, win_obj, "location") };
    defer JS_FreeValue(ctx, loc);
    if (!jsIsUndefined(loc) && !jsIsNull(loc) && !jsIsException(loc)) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (!jsIsUndefined(href) && !jsIsNull(href) && !jsIsException(href)) {
            return href;
        }
        if (jsIsException(href)) clearPendingException(ctx) else JS_FreeValue(ctx, href);
    } else if (jsIsException(loc)) {
        clearPendingException(ctx);
    }
    return jsNewString(ctx, "http://localhost/");
}

fn getBaseLocationHref(ctx: *JSContext): JSValue {
    return getBaseLocationHrefFor(ctx, jsUndefined());
}

struct UrlPartsOut {
    href: []u8;
    origin: []u8;
}

fn resolveUrlPartsWithOwner(ctx: *JSContext, owner_win: JSValue, raw_url_val: JSValue, out: *UrlPartsOut): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (jsIsUndefined(url_ctor) || jsIsException(url_ctor)) {
        if (jsIsException(url_ctor)) clearPendingException(ctx);
        if (raw_s := jsValToOwnedSlice(ctx, raw_url_val)) {
            out.href = raw_s;
            out.origin = dupSlice("");
            return true;
        }
        return false;
    }

    const base_val = getBaseLocationHrefFor(ctx, owner_win);
    defer JS_FreeValue(ctx, base_val);
    let args: [2]JSValue = [raw_url_val, base_val];
    const parsed = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&args)) };
    if (jsIsException(parsed)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, parsed);

    const href_val = unsafe { JS_GetPropertyStr(ctx, parsed, "href") };
    defer JS_FreeValue(ctx, href_val);
    const origin_val = unsafe { JS_GetPropertyStr(ctx, parsed, "origin") };
    defer JS_FreeValue(ctx, origin_val);

    if (href_s := jsValToOwnedSlice(ctx, href_val)) {
        out.href = href_s;
    } else {
        return false;
    }
    if (!jsIsUndefined(origin_val) && !jsIsNull(origin_val) && !jsIsException(origin_val)) {
        if (org_s := jsValToOwnedSlice(ctx, origin_val)) {
            out.origin = org_s;
        } else {
            out.origin = dupSlice("");
        }
    } else {
        out.origin = dupSlice("");
    }
    return true;
}

fn resolveUrlParts(ctx: *JSContext, raw_url_val: JSValue, out: *UrlPartsOut): bool {
    return resolveUrlPartsWithOwner(ctx, jsUndefined(), raw_url_val, out);
}

fn freeHeaderList(list: *ManagedVec<XhrHeaderKV>) {
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        freeSlice(list.items[i].name);
        freeSlice(list.items[i].value);
    }
    list.deinit();
}

fn setOrAppendHeader(list: *ManagedVec<XhrHeaderKV>, name_lower: []const u8, val: []const u8) {
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        if (std.mem.eql(u8, list.items[i].name, name_lower)) {
            const old_val = list.items[i].value;
            let combined_ob = OwnedBytes.init(std.heap.c_allocator);
            defer combined_ob.deinit();
            combined_ob.reserve(old_val.len + 2 + val.len) catch return;
            combined_ob.appendSlice(old_val) catch return;
            combined_ob.appendSlice(", ") catch return;
            combined_ob.appendSlice(val) catch return;
            const combined = combined_ob.toOwnedSlice() catch return;
            freeSlice(old_val);
            list.items[i].value = combined;
            return;
        }
    }
    const kv = XhrHeaderKV{
        name: dupSlice(name_lower),
        value: dupSlice(val),
    };
    list.push(kv) catch {};
}

fn findHeaderValue(list: *const ManagedVec<XhrHeaderKV>, name_lower: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        if (std.mem.eql(u8, list.items[i].name, name_lower)) {
            return list.items[i].value;
        }
    }
    return null;
}

fn xhrIsTaoHeaderAllowed(doc_origin: []const u8, tao_hdr: []const u8): bool {
    if (tao_hdr.len == 0) return false;
    let start: usize = 0;
    while (start <= tao_hdr.len) {
        let end = start;
        while (end < tao_hdr.len && tao_hdr[end] != ',') : (end += 1) {}
        const token = std.mem.trim(u8, tao_hdr[start..end], " \t\r\n");
        if (std.mem.eql(u8, token, "*")) return true;
        if (doc_origin.len > 0 && !std.mem.eql(u8, doc_origin, "null") && std.ascii.eqlIgnoreCase(token, doc_origin)) {
            return true;
        }
        if (end >= tao_hdr.len) break;
        start = end + 1;
    }
    return false;
}

// ---------------------------------------------------------------------------
// 1. XMLHttpRequestEventTarget & XMLHttpRequestUpload
// ---------------------------------------------------------------------------

@c fn qjs_xhr_et_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_xhr_event_target_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*XhrEventTargetData, @ptrCast(ptr.?)) };
    let i: usize = 0;
    while (i < 7) : (i += 1) {
        JS_FreeValueRT(rt, data.handlers[i]);
    }
    // QuickJS opaque state object released by GC finalizer.
    unsafe { std.heap.c_allocator.destroy(data); }
}

@c fn qjs_xhr_et_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_xhr_event_target_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*XhrEventTargetData, @ptrCast(ptr.?)) };
    let i: usize = 0;
    while (i < 7) : (i += 1) {
        JS_MarkValue(rt, data.handlers[i], mark_func);
    }
}

@c fn qjs_xhr_et_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Failed to construct 'XMLHttpRequestEventTarget': Illegal constructor");
}

@c fn qjs_xhr_upload_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_xhr_upload_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*XhrUploadData, @ptrCast(ptr.?)) };
    let i: usize = 0;
    while (i < 7) : (i += 1) {
        JS_FreeValueRT(rt, data.handlers[i]);
    }
    // QuickJS opaque state object released by GC finalizer.
    unsafe { std.heap.c_allocator.destroy(data); }
}

@c fn qjs_xhr_upload_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_xhr_upload_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*XhrUploadData, @ptrCast(ptr.?)) };
    let i: usize = 0;
    while (i < 7) : (i += 1) {
        JS_MarkValue(rt, data.handlers[i], mark_func);
    }
}

@c fn qjs_xhr_upload_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Failed to construct 'XMLHttpRequestUpload': Illegal constructor");
}

fn createXhrUploadObj(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_xhr_upload_class_id);
    if (jsIsException(obj)) return obj;
    // QuickJS opaque state object released by GC finalizer (`qjs_xhr_upload_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(XhrUploadData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let i: usize = 0;
    while (i < 7) : (i += 1) {
        data.handlers[i] = jsNull();
    }
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

fn getHandlerSlotPtr(ctx: *JSContext, this_val: JSValue, idx: usize): (*JSValue)? {
    if (idx < 8) {
        if (ptr := JS_GetOpaque(this_val, g_xhr_class_id)) {
            const d = unsafe { @as(*XhrData, @ptrCast(ptr)) };
            return &d.handlers[idx];
        }
    }
    if (idx < 7) {
        if (ptr := JS_GetOpaque(this_val, g_xhr_upload_class_id)) {
            const d = unsafe { @as(*XhrUploadData, @ptrCast(ptr)) };
            return &d.handlers[idx];
        }
        if (ptr := JS_GetOpaque(this_val, g_xhr_event_target_class_id)) {
            const d = unsafe { @as(*XhrEventTargetData, @ptrCast(ptr)) };
            return &d.handlers[idx];
        }
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

fn xhrEtGetHandler(ctx: *JSContext, this_val: JSValue, idx: usize): JSValue {
    if (slot := getHandlerSlotPtr(ctx, this_val, idx)) {
        return JS_DupValue(ctx, slot.*);
    }
    return jsException();
}

fn xhrEtSetHandler(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, idx: usize): JSValue {
    const slot_opt = getHandlerSlotPtr(ctx, this_val, idx);
    if (slot_opt == null) return jsException();
    const slot = slot_opt.?;
    JS_FreeValue(ctx, slot.*);
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        slot.* = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        slot.* = jsNull();
    }
    syncEventHandlerSlot(ctx, this_val, XHR_HANDLER_NAMES[idx], slot.*);
    return jsUndefined();
}

@c fn qjs_xhr_get_onloadstart(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 0);
}
@c fn qjs_xhr_set_onloadstart(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 0);
}
@c fn qjs_xhr_get_onprogress(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 1);
}
@c fn qjs_xhr_set_onprogress(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 1);
}
@c fn qjs_xhr_get_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 2);
}
@c fn qjs_xhr_set_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 2);
}
@c fn qjs_xhr_get_onerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 3);
}
@c fn qjs_xhr_set_onerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 3);
}
@c fn qjs_xhr_get_onload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 4);
}
@c fn qjs_xhr_set_onload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 4);
}
@c fn qjs_xhr_get_ontimeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 5);
}
@c fn qjs_xhr_set_ontimeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 5);
}
@c fn qjs_xhr_get_onloadend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 6);
}
@c fn qjs_xhr_set_onloadend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 6);
}
@c fn qjs_xhr_get_onreadystatechange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return xhrEtGetHandler(ctx, this_val, 7);
}
@c fn qjs_xhr_set_onreadystatechange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return xhrEtSetHandler(ctx, this_val, argc, argv, 7);
}

// ---------------------------------------------------------------------------
// 2. XMLHttpRequest
// ---------------------------------------------------------------------------

@c fn qjs_xhr_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_xhr_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    let i: usize = 0;
    while (i < 8) : (i += 1) {
        JS_FreeValueRT(rt, data.handlers[i]);
    }
    JS_FreeValueRT(rt, data.response_val);
    JS_FreeValueRT(rt, data.response_xml);
    JS_FreeValueRT(rt, data.upload_obj);
    freeSlice(data.status_text);
    freeSlice(data.response_url);
    freeSlice(data.response_type);
    freeSlice(data.response_text);
    freeSlice(data.method);
    freeSlice(data.url);
    freeSlice(data.override_mime);
    freeHeaderList(&data.req_headers);
    freeHeaderList(&data.resp_headers);
    // QuickJS opaque state object released by GC finalizer.
    unsafe { std.heap.c_allocator.destroy(data); }
}

@c fn qjs_xhr_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_xhr_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    let i: usize = 0;
    while (i < 8) : (i += 1) {
        JS_MarkValue(rt, data.handlers[i], mark_func);
    }
    JS_MarkValue(rt, data.response_val, mark_func);
    JS_MarkValue(rt, data.response_xml, mark_func);
    JS_MarkValue(rt, data.upload_obj, mark_func);
}

@c fn qjs_xhr_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'XMLHttpRequest': Please use the 'new' operator.");
    }
    const obj = JS_NewObjectClass(ctx, g_xhr_class_id);
    if (jsIsException(obj)) return obj;

    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(proto) && !jsIsException(proto) && proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    if (jsIsException(proto)) clearPendingException(ctx) else JS_FreeValue(ctx, proto);

    // QuickJS opaque state object released by GC finalizer (`qjs_xhr_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(XhrData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = XhrData{
        handlers: [jsNull(); 8],
        ready_state: 0,
        status: 0,
        status_text: dupSlice(""),
        response_url: dupSlice(""),
        response_type: dupSlice(""),
        response_text: dupSlice(""),
        response_val: jsNewString(ctx, ""),
        response_xml: jsNull(),
        timeout_ms: 0,
        with_credentials: false,
        method: dupSlice("GET"),
        url: dupSlice(""),
        async_flag: true,
        aborted: false,
        sent_flag: false,
        override_mime: dupSlice(""),
        req_headers: ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator),
        resp_headers: ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator),
        upload_obj: jsUndefined(),
        send_gen: 0,
        timeout_timer_id: 0,
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

fn xhrEmit(ctx: *JSContext, xhr_obj: JSValue, data: *XhrData, evt_type: []const u8, handler_idx: usize) {
    const evt = createEventObj(ctx, evt_type);
    defer JS_FreeValue(ctx, evt);
    dispatchTargetEvent(ctx, xhr_obj, evt, data.handlers[handler_idx]);
}

fn createProgressEventObj(ctx: *JSContext, evt_type: []const u8, loaded: usize, total: usize): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "ProgressEvent") };
    defer JS_FreeValue(ctx, ctor);
    if (!jsIsUndefined(ctor) && !jsIsException(ctor)) {
        const type_val = newJsStr(ctx, evt_type);
        const init_obj = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "lengthComputable", jsBool(total > 0));
            * = JS_SetPropertyStr(ctx, init_obj, "loaded", jsInt(@as(i32, @intCast(loaded))));
            * = JS_SetPropertyStr(ctx, init_obj, "total", jsInt(@as(i32, @intCast(total))));
        }
        let args: [2]JSValue = [type_val, init_obj];
        const evt = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, type_val);
        JS_FreeValue(ctx, init_obj);
        if (!jsIsException(evt)) {
            return evt;
        }
        clearPendingException(ctx);
    } else if (jsIsException(ctor)) {
        clearPendingException(ctx);
    }
    return createEventObj(ctx, evt_type);
}

fn xhrEmitUpload(ctx: *JSContext, data: *XhrData, evt_type: []const u8, handler_idx: usize, loaded: usize, total: usize) {
    if (jsIsUndefined(data.upload_obj) || jsIsNull(data.upload_obj)) return;
    const up_ptr = JS_GetOpaque(data.upload_obj, g_xhr_upload_class_id);
    if (up_ptr == null) return;
    const up_d = unsafe { @as(*XhrUploadData, @ptrCast(up_ptr.?)) };
    const evt = createProgressEventObj(ctx, evt_type, loaded, total);
    defer JS_FreeValue(ctx, evt);
    dispatchTargetEvent(ctx, data.upload_obj, evt, up_d.handlers[handler_idx]);
}

@c fn qjs_xhr_on_network_upload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const xhr_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(xhr_obj, g_xhr_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.aborted || (magic != 0 && @as(u32, @intCast(magic)) != d.send_gen)) return jsUndefined();
    let total: usize = 0;
    if (argc >= 1) {
        let len_i32: i32 = 0;
        if (JS_ToInt32(ctx, &len_i32, unsafe { argv[0] }) == 0 && len_i32 > 0) {
            total = @as(usize, @intCast(len_i32));
        }
    }
    xhrEmitUpload(ctx, d, "progress", 1, total, total);
    xhrEmitUpload(ctx, d, "load", 4, total, total);
    xhrEmitUpload(ctx, d, "loadend", 6, total, total);
    return jsUndefined();
}

@c fn qjs_xhr_get_ready_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, d.ready_state));
}

@c fn qjs_xhr_get_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, d.status));
}

@c fn qjs_xhr_get_status_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.status_text);
}

@c fn qjs_xhr_get_response_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.response_url);
}

@c fn qjs_xhr_get_response_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.response_type);
}

@c fn qjs_xhr_set_response_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.ready_state == 3 || d.ready_state == 4) {
        return throwDOMException(ctx, "Failed to set the 'responseType' property on 'XMLHttpRequest': The response type cannot be changed for synchronous requests made from a document.", "InvalidStateError");
    }
    if (argc < 1) return jsUndefined();
    if (rt_s := jsValToOwnedSlice(ctx, unsafe { argv[0] })) {
        defer freeSlice(rt_s);
        if (std.mem.eql(u8, rt_s, "") ||
            std.mem.eql(u8, rt_s, "arraybuffer") ||
            std.mem.eql(u8, rt_s, "blob") ||
            std.mem.eql(u8, rt_s, "document") ||
            std.mem.eql(u8, rt_s, "json") ||
            std.mem.eql(u8, rt_s, "text"))
        {
            freeSlice(d.response_type);
            d.response_type = dupSlice(rt_s);
        }
    }
    return jsUndefined();
}

@c fn qjs_xhr_get_response(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.ready_state < 3 && d.response_type.len > 0 && !std.mem.eql(u8, d.response_type, "text")) {
        return jsNull();
    }
    return JS_DupValue(ctx, d.response_val);
}

@c fn qjs_xhr_get_response_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.response_type.len > 0 && !std.mem.eql(u8, d.response_type, "text")) {
        return throwDOMException(ctx, "Failed to read the 'responseText' property from 'XMLHttpRequest': The value is only accessible if the object's 'responseType' is '' or 'text'.", "InvalidStateError");
    }
    return newJsStr(ctx, d.response_text);
}

@c fn qjs_xhr_get_response_xml(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.response_type.len > 0 && !std.mem.eql(u8, d.response_type, "document")) {
        return throwDOMException(ctx, "Failed to read the 'responseXML' property from 'XMLHttpRequest': The value is only accessible if the object's 'responseType' is '' or 'document'.", "InvalidStateError");
    }
    return JS_DupValue(ctx, d.response_xml);
}

@c fn qjs_xhr_get_timeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, d.timeout_ms));
}

@c fn qjs_xhr_set_timeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (argc >= 1) {
        let v: i32 = 0;
        if (JS_ToInt32(ctx, &v, unsafe { argv[0] }) < 0) return jsException();
        d.timeout_ms = if (v > 0) @as(u32, v) else 0;
    }
    return jsUndefined();
}

@c fn qjs_xhr_get_with_credentials(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    return jsBool(d.with_credentials);
}

@c fn qjs_xhr_set_with_credentials(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.ready_state != 0 && d.ready_state != 1) {
        return throwDOMException(ctx, "Failed to set the 'withCredentials' property on 'XMLHttpRequest': The state must be UNSENT or OPENED.", "InvalidStateError");
    }
    if (argc >= 1) {
        d.with_credentials = jsToBool(ctx, unsafe { argv[0] });
    }
    return jsUndefined();
}

@c fn qjs_xhr_get_upload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (jsIsUndefined(d.upload_obj)) {
        d.upload_obj = createXhrUploadObj(ctx);
        if (jsIsException(d.upload_obj)) {
            d.upload_obj = jsUndefined();
            return jsException();
        }
    }
    return JS_DupValue(ctx, d.upload_obj);
}

@c fn qjs_xhr_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'open' on 'XMLHttpRequest': 2 arguments required.");
    }
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };

    const m_opt = jsValToOwnedSlice(ctx, unsafe { argv[0] });
    if (m_opt == null) return jsException();
    const raw_method = m_opt.?;
    defer freeSlice(raw_method);
    if (!isValidHeaderName(raw_method)) {
        return throwDOMException(ctx, "Failed to execute 'open' on 'XMLHttpRequest': Invalid HTTP method.", "SyntaxError");
    }
    if (std.ascii.eqlIgnoreCase(raw_method, "CONNECT") ||
        std.ascii.eqlIgnoreCase(raw_method, "TRACE") ||
        std.ascii.eqlIgnoreCase(raw_method, "TRACK"))
    {
        return throwDOMException(ctx, "Failed to execute 'open' on 'XMLHttpRequest': Forbidden HTTP method.", "SecurityError");
    }
    const is_std_method = std.ascii.eqlIgnoreCase(raw_method, "DELETE") ||
        std.ascii.eqlIgnoreCase(raw_method, "GET") ||
        std.ascii.eqlIgnoreCase(raw_method, "HEAD") ||
        std.ascii.eqlIgnoreCase(raw_method, "OPTIONS") ||
        std.ascii.eqlIgnoreCase(raw_method, "POST") ||
        std.ascii.eqlIgnoreCase(raw_method, "PUT");
    let norm_method_ob = OwnedBytes.init(std.heap.c_allocator);
    defer norm_method_ob.deinit();
    norm_method_ob.reserve(raw_method.len) catch return jsException();
    let mi: usize = 0;
    while (mi < raw_method.len) : (mi += 1) {
        norm_method_ob.appendByte(if (is_std_method) std.ascii.toUpper(raw_method[mi]) else raw_method[mi]) catch return jsException();
    }
    const norm_method = norm_method_ob.toOwnedSlice() catch return jsException();
    freeSlice(d.method);
    d.method = norm_method;

    const owner_win = unsafe { JS_GetPropertyStr(ctx, this_val, "_ownerWindow") };
    defer JS_FreeValue(ctx, owner_win);
    let resolved = UrlPartsOut{ href: "", origin: "" };
    if (resolveUrlPartsWithOwner(ctx, owner_win, unsafe { argv[1] }, &resolved)) {
        freeSlice(resolved.origin);
        freeSlice(d.url);
        d.url = resolved.href;
    } else {
        return throwDOMException(ctx, "Failed to execute 'open' on 'XMLHttpRequest': Invalid URL.", "SyntaxError");
    }

    if (argc >= 4) {
        let username_s: []u8 = "";
        let has_username = false;
        let password_s: []u8 = "";
        let has_password = false;
        defer {
            if (has_username) freeSlice(username_s);
            if (has_password) freeSlice(password_s);
        }

        const u_arg = unsafe { argv[3] };
        if (!jsIsUndefined(u_arg) && !jsIsNull(u_arg)) {
            if (us := jsValToOwnedSlice(ctx, u_arg)) {
                username_s = us;
                has_username = true;
            } else {
                clearPendingException(ctx);
            }
        }
        if (argc >= 5) {
            const p_arg = unsafe { argv[4] };
            if (!jsIsUndefined(p_arg) && !jsIsNull(p_arg)) {
                if (ps := jsValToOwnedSlice(ctx, p_arg)) {
                    password_s = ps;
                    has_password = true;
                } else {
                    clearPendingException(ctx);
                }
            }
        }

        if ((has_username && username_s.len > 0) || (has_password && password_s.len > 0)) {
            const global = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global);
            const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
            defer JS_FreeValue(ctx, url_ctor);
            if (jsIsException(url_ctor)) {
                clearPendingException(ctx);
            } else if (!jsIsUndefined(url_ctor)) {
                let u_args: [1]JSValue = [newJsStr(ctx, d.url)];
                defer JS_FreeValue(ctx, u_args[0]);
                const u_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&u_args)) };
                if (jsIsException(u_obj)) {
                    clearPendingException(ctx);
                } else {
                    defer JS_FreeValue(ctx, u_obj);
                    if (has_username) {
                        const rc_u = unsafe { JS_SetPropertyStr(ctx, u_obj, "username", newJsStr(ctx, username_s)) };
                        if (rc_u < 0) clearPendingException(ctx);
                    }
                    if (has_password) {
                        const rc_p = unsafe { JS_SetPropertyStr(ctx, u_obj, "password", newJsStr(ctx, password_s)) };
                        if (rc_p < 0) clearPendingException(ctx);
                    }
                    const href_val = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
                    defer JS_FreeValue(ctx, href_val);
                    if (jsIsException(href_val)) {
                        clearPendingException(ctx);
                    } else if (href_s := jsValToOwnedSlice(ctx, href_val)) {
                        freeSlice(d.url);
                        d.url = href_s;
                    } else {
                        clearPendingException(ctx);
                    }
                }
            }
        }
    }

    d.async_flag = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] })) jsToBool(ctx, unsafe { argv[2] }) else true;
    xhrClearTimeoutTimer(ctx, d);
    d.send_gen +%= 1;
    freeHeaderList(&d.req_headers);
    d.req_headers = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
    freeHeaderList(&d.resp_headers);
    d.resp_headers = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
    d.aborted = false;
    d.sent_flag = false;
    d.status = 0;
    freeSlice(d.status_text);
    d.status_text = dupSlice("");
    freeSlice(d.response_url);
    d.response_url = dupSlice("");
    freeSlice(d.response_text);
    d.response_text = dupSlice("");
    JS_FreeValue(ctx, d.response_val);
    d.response_val = if (d.response_type.len == 0 || std.mem.eql(u8, d.response_type, "text")) jsNewString(ctx, "") else jsNull();
    JS_FreeValue(ctx, d.response_xml);
    d.response_xml = jsNull();

    d.ready_state = 1;
    xhrEmit(ctx, this_val, d, "readystatechange", 7);
    return jsUndefined();
}

@c fn qjs_xhr_set_request_header(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setRequestHeader' on 'XMLHttpRequest': 2 arguments required.");
    }
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.ready_state != 1) {
        return throwDOMException(ctx, "Failed to execute 'setRequestHeader' on 'XMLHttpRequest': The object's state must be OPENED.", "InvalidStateError");
    }

    const name_opt = jsValToOwnedSlice(ctx, unsafe { argv[0] });
    if (name_opt == null) return jsException();
    const name = name_opt.?;
    defer freeSlice(name);

    if (!isValidHeaderName(name)) {
        return throwDOMException(ctx, "Failed to execute 'setRequestHeader' on 'XMLHttpRequest': Invalid HTTP header field name.", "SyntaxError");
    }

    const val_opt = jsValToOwnedSlice(ctx, unsafe { argv[1] });
    if (val_opt == null) return jsException();
    const raw_val = val_opt.?;
    defer freeSlice(raw_val);

    const trimmed_val = stripHttpWhitespace(raw_val);
    if (!isValidHeaderValue(trimmed_val)) {
        return throwDOMException(ctx, "Failed to execute 'setRequestHeader' on 'XMLHttpRequest': Invalid HTTP header field value.", "SyntaxError");
    }

    if (isForbiddenRequestHeader(name, trimmed_val)) {
        return jsUndefined();
    }

    const lower_name = asciiLowerSlice(name);
    defer freeSlice(lower_name);
    setOrAppendHeader(&d.req_headers, lower_name, trimmed_val);
    return jsUndefined();
}

@c fn qjs_xhr_get_response_header(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getResponseHeader' on 'XMLHttpRequest': 1 argument required.");
    }
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    const name_opt = jsValToOwnedSlice(ctx, unsafe { argv[0] });
    if (name_opt == null) return jsException();
    const name = name_opt.?;
    defer freeSlice(name);
    const lower = asciiLowerSlice(name);
    defer freeSlice(lower);

    if (v := findHeaderValue(&d.resp_headers, lower)) {
        return newJsStr(ctx, v);
    }
    return jsNull();
}

@c fn qjs_xhr_get_all_response_headers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.resp_headers.items.len == 0) {
        return jsNewString(ctx, "");
    }

    // Collect indices and sort by header name ascending
    const count = d.resp_headers.items.len;
    let indices_vec = ManagedVec<usize>.init(std.heap.c_allocator);
    defer indices_vec.deinit();
    indices_vec.reserve(count) catch return jsNewString(ctx, "");
    let i: usize = 0;
    while (i < count) : (i += 1) {
        indices_vec.push(i) catch return jsNewString(ctx, "");
    }
    let indices = indices_vec.items;
    // Simple insertion sort (response headers count is small)
    let a: usize = 1;
    while (a < count) : (a += 1) {
        const key_idx = indices[a];
        let b: usize = a;
        while (b > 0 && std.mem.order(u8, d.resp_headers.items[indices[b - 1]].name, d.resp_headers.items[key_idx].name) == .gt) {
            indices[b] = indices[b - 1];
            b -= 1;
        }
        indices[b] = key_idx;
    }

    let out = OwnedBytes.init(std.heap.c_allocator);
    defer out.deinit();
    let k: usize = 0;
    while (k < count) : (k += 1) {
        const kv = d.resp_headers.items[indices[k]];
        out.appendSlice(kv.name) catch break;
        out.appendSlice(": ") catch break;
        out.appendSlice(kv.value) catch break;
        out.appendSlice("\r\n") catch break;
    }
    return newJsStr(ctx, out.asSlice());
}

@c fn qjs_xhr_override_mime_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'overrideMimeType' on 'XMLHttpRequest': 1 argument required.");
    }
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.ready_state == 3 || d.ready_state == 4) {
        return throwDOMException(ctx, "Failed to execute 'overrideMimeType' on 'XMLHttpRequest': The state must not be LOADING or DONE.", "InvalidStateError");
    }
    const m_opt = jsValToOwnedSlice(ctx, unsafe { argv[0] });
    if (m_opt == null) return jsException();
    freeSlice(d.override_mime);
    d.override_mime = m_opt.?;
    return jsUndefined();
}

fn xhrClearTimeoutTimer(ctx: *JSContext, d: *XhrData) {
    if (d.timeout_timer_id <= 0) return;
    const tid = d.timeout_timer_id;
    d.timeout_timer_id = 0;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const clear_fn = unsafe { JS_GetPropertyStr(ctx, global, "clearTimeout") };
    defer JS_FreeValue(ctx, clear_fn);
    if (JS_IsFunction(ctx, clear_fn)) {
        let args: [1]JSValue = [jsInt(tid)];
        const cr = unsafe { JS_Call(ctx, clear_fn, global, 1, @ptrCast(&args)) };
        if (jsIsException(cr)) clearPendingException(ctx) else JS_FreeValue(ctx, cr);
    } else if (jsIsException(clear_fn)) {
        clearPendingException(ctx);
    }
}

@c fn qjs_xhr_on_timeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const xhr_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(xhr_obj, g_xhr_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.aborted || d.ready_state == 0 || d.ready_state == 4 || @as(u32, @intCast(magic)) != d.send_gen) {
        return jsUndefined();
    }
    d.timeout_timer_id = 0;
    d.aborted = true;
    d.sent_flag = false;
    d.status = 0;
    freeSlice(d.status_text);
    d.status_text = dupSlice("");
    freeHeaderList(&d.resp_headers);
    d.resp_headers = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
    freeSlice(d.response_url);
    d.response_url = dupSlice("");
    freeSlice(d.response_text);
    d.response_text = dupSlice("");
    JS_FreeValue(ctx, d.response_val);
    d.response_val = if (d.response_type.len == 0 || std.mem.eql(u8, d.response_type, "text")) jsNewString(ctx, "") else jsNull();
    JS_FreeValue(ctx, d.response_xml);
    d.response_xml = jsNull();

    d.ready_state = 4;
    xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
    xhrEmit(ctx, xhr_obj, d, "timeout", 5);
    xhrEmit(ctx, xhr_obj, d, "loadend", 6);
    return jsUndefined();
}

@c fn qjs_xhr_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    xhrClearTimeoutTimer(ctx, d);
    d.send_gen +%= 1;
    const was_active = (d.ready_state == 1 && d.sent_flag) || d.ready_state == 2 || d.ready_state == 3;
    d.aborted = true;
    d.sent_flag = false;
    d.status = 0;
    freeSlice(d.status_text);
    d.status_text = dupSlice("");
    freeHeaderList(&d.resp_headers);
    d.resp_headers = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
    freeSlice(d.response_url);
    d.response_url = dupSlice("");
    freeSlice(d.response_text);
    d.response_text = dupSlice("");
    JS_FreeValue(ctx, d.response_val);
    d.response_val = if (d.response_type.len == 0 || std.mem.eql(u8, d.response_type, "text")) jsNewString(ctx, "") else jsNull();
    JS_FreeValue(ctx, d.response_xml);
    d.response_xml = jsNull();

    if (was_active) {
        d.ready_state = 4;
        xhrEmit(ctx, this_val, d, "readystatechange", 7);
        if (d.ready_state == 4) {
            xhrEmit(ctx, this_val, d, "abort", 2);
        }
        if (d.ready_state == 4) {
            xhrEmit(ctx, this_val, d, "loadend", 6);
        }
        if (d.ready_state == 4) {
            d.ready_state = 0;
        }
    } else {
        d.ready_state = 0;
    }
    return jsUndefined();
}

fn parseDocumentResponse(ctx: *JSContext, xhr_obj: JSValue, d: *XhrData, body_text: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let dp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMParser") };
    if (jsIsUndefined(dp_ctor) || jsIsNull(dp_ctor) || jsIsException(dp_ctor)) {
        if (jsIsException(dp_ctor)) clearPendingException(ctx) else JS_FreeValue(ctx, dp_ctor);
        dp_ctor = jsUndefined();
        const owner_win = unsafe { JS_GetPropertyStr(ctx, xhr_obj, "_ownerWindow") };
        defer JS_FreeValue(ctx, owner_win);
        if (jsIsException(owner_win)) {
            clearPendingException(ctx);
        } else if (!jsIsUndefined(owner_win) && !jsIsNull(owner_win)) {
            dp_ctor = unsafe { JS_GetPropertyStr(ctx, owner_win, "DOMParser") };
            if (jsIsException(dp_ctor)) {
                clearPendingException(ctx);
                dp_ctor = jsUndefined();
            }
        }
        if (jsIsUndefined(dp_ctor) || jsIsNull(dp_ctor)) {
            JS_FreeValue(ctx, dp_ctor);
            dp_ctor = jsUndefined();
            const owner_doc = unsafe { JS_GetPropertyStr(ctx, xhr_obj, "_ownerDoc") };
            defer JS_FreeValue(ctx, owner_doc);
            if (jsIsException(owner_doc)) {
                clearPendingException(ctx);
            } else if (!jsIsUndefined(owner_doc) && !jsIsNull(owner_doc)) {
                const default_view = unsafe { JS_GetPropertyStr(ctx, owner_doc, "defaultView") };
                defer JS_FreeValue(ctx, default_view);
                if (jsIsException(default_view)) {
                    clearPendingException(ctx);
                } else if (!jsIsUndefined(default_view) && !jsIsNull(default_view)) {
                    dp_ctor = unsafe { JS_GetPropertyStr(ctx, default_view, "DOMParser") };
                    if (jsIsException(dp_ctor)) {
                        clearPendingException(ctx);
                        dp_ctor = jsUndefined();
                    }
                }
            }
        }
    }
    defer JS_FreeValue(ctx, dp_ctor);
    if (jsIsUndefined(dp_ctor) || jsIsNull(dp_ctor) || jsIsException(dp_ctor)) {
        if (jsIsException(dp_ctor)) clearPendingException(ctx);
        return jsNull();
    }

    let parse_mime: []const u8 = "text/html";
    let raw_ct: []const u8 = "";
    if (d.override_mime.len > 0) {
        raw_ct = d.override_mime;
    } else if (ct_val := findHeaderValue(&d.resp_headers, "content-type")) {
        raw_ct = ct_val;
    }
    let mime_lower: []u8 = "";
    defer freeSlice(mime_lower);
    if (raw_ct.len > 0) {
        const semi_opt = std.mem.indexOfScalar(u8, raw_ct, ';');
        const base_ct = if (semi_opt != null) raw_ct[0..semi_opt.?] else raw_ct;
        const trimmed = std.mem.trim(u8, base_ct, " \t\r\n");
        mime_lower = asciiLowerSlice(trimmed);
        if (std.mem.eql(u8, mime_lower, "text/html")) {
            parse_mime = "text/html";
        } else if (std.mem.eql(u8, mime_lower, "text/xml") ||
            std.mem.eql(u8, mime_lower, "application/xml") ||
            std.mem.eql(u8, mime_lower, "image/svg+xml") ||
            std.mem.eql(u8, mime_lower, "application/xhtml+xml") ||
            std.mem.endsWith(u8, mime_lower, "+xml"))
        {
            parse_mime = mime_lower;
        } else {
            return jsNull();
        }
    } else {
        const target_url = if (d.response_url.len > 0) d.response_url else d.url;
        if (std.mem.endsWith(u8, target_url, ".xml") || std.mem.indexOf(u8, target_url, ".xml?") != null) {
            parse_mime = "application/xml";
        }
    }

    const dp_inst = unsafe { JS_CallConstructor(ctx, dp_ctor, 0, @ptrCast(&global)) };
    if (jsIsException(dp_inst)) {
        clearPendingException(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, dp_inst);

    const parse_fn = unsafe { JS_GetPropertyStr(ctx, dp_inst, "parseFromString") };
    defer JS_FreeValue(ctx, parse_fn);
    if (!JS_IsFunction(ctx, parse_fn)) return jsNull();

    const text_val = newJsStr(ctx, body_text);
    const mime_val = newJsStr(ctx, parse_mime);
    let args: [2]JSValue = [text_val, mime_val];
    const prev_bypass_dp = ttSetBypassDomParser(true);
    const doc = unsafe { JS_Call(ctx, parse_fn, dp_inst, 2, @ptrCast(&args)) };
    * = ttSetBypassDomParser(prev_bypass_dp);
    JS_FreeValue(ctx, text_val);
    JS_FreeValue(ctx, mime_val);
    if (jsIsException(doc)) {
        clearPendingException(ctx);
        return jsNull();
    }
    if (!jsIsNull(doc) && !jsIsUndefined(doc) && !std.mem.eql(u8, parse_mime, "text/html")) {
        unsafe { * = JS_SetPropertyStr(ctx, doc, "contentType", newJsStr(ctx, parse_mime)); }
    }
    if (!jsIsNull(doc) && !jsIsUndefined(doc) && d.response_url.len > 0) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, doc, "URL", newJsStr(ctx, d.response_url), JS_PROP_C_W_E);
            * = JS_DefinePropertyValueStr(ctx, doc, "documentURI", newJsStr(ctx, d.response_url), JS_PROP_C_W_E);
            * = JS_DefinePropertyValueStr(ctx, doc, "baseURI", newJsStr(ctx, d.response_url), JS_PROP_C_W_E);
        }
    }
    return doc;
}

fn createBlobResponse(ctx: *JSContext, d: *const XhrData, bytes: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const blob_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Blob") };
    defer JS_FreeValue(ctx, blob_ctor);
    if (!JS_IsFunction(ctx, blob_ctor)) {
        if (jsIsException(blob_ctor)) clearPendingException(ctx);
        return jsNull();
    }

    const u8_arr = if (bytes.len > 0)
        unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(bytes.ptr), bytes.len) }
    else
        unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast("".ptr), 0) };
    if (jsIsException(u8_arr)) {
        clearPendingException(ctx);
        return jsNull();
    }

    const parts = JS_NewArray(ctx);
    if (jsIsException(parts)) {
        clearPendingException(ctx);
        JS_FreeValue(ctx, u8_arr);
        return jsNull();
    }
    * = JS_SetPropertyUint32(ctx, parts, 0, u8_arr);

    let raw_ct: []const u8 = "";
    if (d.override_mime.len > 0) {
        raw_ct = d.override_mime;
    } else if (ct_val := findHeaderValue(&d.resp_headers, "content-type")) {
        raw_ct = ct_val;
    }
    const opts = JS_NewObject(ctx);
    if (!jsIsException(opts)) {
        unsafe { * = JS_SetPropertyStr(ctx, opts, "type", newJsStr(ctx, raw_ct)); }
    } else {
        clearPendingException(ctx);
    }

    let c_args: [2]JSValue = [parts, opts];
    const blob_val = unsafe { JS_CallConstructor(ctx, blob_ctor, 2, @ptrCast(&c_args)) };
    JS_FreeValue(ctx, parts);
    JS_FreeValue(ctx, opts);
    if (jsIsException(blob_val)) {
        clearPendingException(ctx);
        return jsNull();
    }
    return blob_val;
}

fn parseJsonResponseBytes(ctx: *JSContext, bytes: []const u8): JSValue {
    let payload = bytes;
    if (payload.len >= 3 && payload[0] == 0xef && payload[1] == 0xbb && payload[2] == 0xbf) {
        payload = payload[3..];
    }
    if (payload.len == 0) return jsNull();
    let cbuf = OwnedBytes.init(std.heap.c_allocator);
    defer cbuf.deinit();
    cbuf.appendSlice(payload) catch return jsNull();
    cbuf.appendByte(0) catch return jsNull();
    const parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(cbuf.items.ptr), payload.len, "<xhr>") };
    if (jsIsException(parsed)) {
        clearPendingException(ctx);
        return jsNull();
    }
    return parsed;
}

fn xhrIsXmlMimeResponse(d: *const XhrData): bool {
    let raw_ct: []const u8 = "";
    if (d.override_mime.len > 0) {
        raw_ct = d.override_mime;
    } else if (ct_val := findHeaderValue(&d.resp_headers, "content-type")) {
        raw_ct = ct_val;
    }
    if (raw_ct.len > 0) {
        const semi_opt = std.mem.indexOfScalar(u8, raw_ct, ';');
        const base_ct = if (semi_opt != null) raw_ct[0..semi_opt.?] else raw_ct;
        const trimmed = std.mem.trim(u8, base_ct, " \t\r\n");
        const mime_lower = asciiLowerSlice(trimmed);
        defer freeSlice(mime_lower);
        return std.mem.eql(u8, mime_lower, "text/xml") ||
            std.mem.eql(u8, mime_lower, "application/xml") ||
            std.mem.endsWith(u8, mime_lower, "+xml");
    }
    const target_url = if (d.response_url.len > 0) d.response_url else d.url;
    return std.mem.endsWith(u8, target_url, ".xml") || std.mem.indexOf(u8, target_url, ".xml?") != null;
}

fn finalizeXhrTextResponse(ctx: *JSContext, xhr_obj: JSValue, d: *XhrData, text: []const u8) {
    xhrClearTimeoutTimer(ctx, d);
    d.ready_state = 3;
    xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
    if (d.aborted) return;

    freeSlice(d.response_text);
    d.response_text = dupSlice(text);
    JS_FreeValue(ctx, d.response_val);
    JS_FreeValue(ctx, d.response_xml);
    d.response_xml = jsNull();

    if (std.mem.eql(u8, d.response_type, "arraybuffer")) {
        if (text.len == 0) {
            d.response_val = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast("".ptr), 0) };
        } else {
            d.response_val = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(text.ptr), text.len) };
        }
    } else if (std.mem.eql(u8, d.response_type, "blob")) {
        d.response_val = createBlobResponse(ctx, d, text);
    } else if (std.mem.eql(u8, d.response_type, "json")) {
        d.response_val = parseJsonResponseBytes(ctx, text);
    } else if (std.mem.eql(u8, d.response_type, "document")) {
        const doc = parseDocumentResponse(ctx, xhr_obj, d, text);
        d.response_val = JS_DupValue(ctx, doc);
        d.response_xml = doc;
    } else {
        d.response_val = newJsStr(ctx, text);
        if (d.response_type.len == 0 && xhrIsXmlMimeResponse(d)) {
            d.response_xml = parseDocumentResponse(ctx, xhr_obj, d, text);
        }
    }

    d.sent_flag = false;
    d.ready_state = 4;
    xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
    xhrEmit(ctx, xhr_obj, d, "load", 4);
    xhrEmit(ctx, xhr_obj, d, "loadend", 6);
}

@c fn qjs_xhr_header_foreach_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const xhr_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(xhr_obj, g_xhr_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };

    const k_opt = jsValToOwnedSlice(ctx, unsafe { argv[1] });
    const v_opt = jsValToOwnedSlice(ctx, unsafe { argv[0] });
    if (k_opt != null && v_opt != null) {
        const k = k_opt.?;
        const v = v_opt.?;
        const lower = asciiLowerSlice(k);
        setOrAppendHeader(&d.resp_headers, lower, v);
        freeSlice(lower);
        freeSlice(k);
        freeSlice(v);
    } else {
        if (k_opt != null) freeSlice(k_opt.?);
        if (v_opt != null) freeSlice(v_opt.?);
    }
    return jsUndefined();
}

fn xhrEqAsciiIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        const ca = if (a[i] >= 'A' && a[i] <= 'Z') a[i] + 32 else a[i];
        const cb = if (b[i] >= 'A' && b[i] <= 'Z') b[i] + 32 else b[i];
        if (ca != cb) return false;
    }
    return true;
}

fn xhrIsReplacementEncoding(charset: []const u8): bool {
    if (lbl := lookupEncodingLabel(charset)) {
        if (lbl == EncodingLabel.Replacement) return true;
    }
    return xhrEqAsciiIgnoreCase(charset, "replacement") ||
        xhrEqAsciiIgnoreCase(charset, "csiso2022kr") ||
        xhrEqAsciiIgnoreCase(charset, "hz-gb-2312") ||
        xhrEqAsciiIgnoreCase(charset, "iso-2022-kr") ||
        xhrEqAsciiIgnoreCase(charset, "iso-2022-cn") ||
        xhrEqAsciiIgnoreCase(charset, "iso-2022-cn-ext");
}

fn xhrExtractCharsetFromMime(mime: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < mime.len) : (i += 1) {
        if (mime[i] == ';') {
            let j = i + 1;
            while (j < mime.len && (mime[j] == ' ' || mime[j] == '\t')) : (j += 1) {}
            if (j + 7 <= mime.len && xhrEqAsciiIgnoreCase(mime[j..j + 7], "charset")) {
                j += 7;
                while (j < mime.len && (mime[j] == ' ' || mime[j] == '\t')) : (j += 1) {}
                if (j < mime.len && mime[j] == '=') {
                    j += 1;
                    while (j < mime.len && (mime[j] == ' ' || mime[j] == '\t')) : (j += 1) {}
                    if (j < mime.len && mime[j] == '"') {
                        j += 1;
                        let end = j;
                        while (end < mime.len && mime[end] != '"') : (end += 1) {}
                        if (end > j) return mime[j..end];
                    } else {
                        let end = j;
                        while (end < mime.len && mime[end] != ';' && mime[end] != ' ' && mime[end] != '\t') : (end += 1) {}
                        if (end > j) return mime[j..end];
                    }
                }
            }
        }
    }
    return null;
}

fn xhrTryTextDecoder(ctx: *JSContext, charset: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const td_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TextDecoder") };
    defer JS_FreeValue(ctx, td_ctor);
    if (!JS_IsFunction(ctx, td_ctor)) return jsUndefined();
    const enc_val = newJsStr(ctx, charset);
    defer JS_FreeValue(ctx, enc_val);
    let args: [1]JSValue = [enc_val];
    const td = unsafe { JS_CallConstructor(ctx, td_ctor, 1, @ptrCast(&args)) };
    if (jsIsException(td)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return td;
}

fn xhrDecodeResponseBytes(ctx: *JSContext, d: *const XhrData, bytes: []const u8): []u8 {
    let td = jsUndefined();

    if (d.override_mime.len > 0) {
        if (cs := xhrExtractCharsetFromMime(d.override_mime)) {
            if (xhrIsReplacementEncoding(cs)) {
                return dupSlice(if (bytes.len > 0) "\xEF\xBF\xBD" else "");
            }
            td = xhrTryTextDecoder(ctx, cs);
        }
    }

    if (jsIsUndefined(td)) {
        if (ct := findHeaderValue(&d.resp_headers, "content-type")) {
            if (cs := xhrExtractCharsetFromMime(ct)) {
                if (xhrIsReplacementEncoding(cs)) {
                    return dupSlice(if (bytes.len > 0) "\xEF\xBF\xBD" else "");
                }
                td = xhrTryTextDecoder(ctx, cs);
            }
        }
    }

    if (jsIsUndefined(td)) {
        let bom_enc: []const u8 = "utf-8";
        if (bytes.len >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb && bytes[2] == 0xbf) {
            bom_enc = "utf-8";
        } else if (bytes.len >= 2 && bytes[0] == 0xfe && bytes[1] == 0xff) {
            bom_enc = "utf-16be";
        } else if (bytes.len >= 2 && bytes[0] == 0xff && bytes[1] == 0xfe) {
            bom_enc = "utf-16le";
        }
        td = xhrTryTextDecoder(ctx, bom_enc);
    }

    if (jsIsUndefined(td)) return dupSlice("");
    defer JS_FreeValue(ctx, td);

    const dec_fn = unsafe { JS_GetPropertyStr(ctx, td, "decode") };
    defer JS_FreeValue(ctx, dec_fn);
    if (!JS_IsFunction(ctx, dec_fn)) return dupSlice("");

    const u8_arr = if (bytes.len > 0) unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(bytes.ptr), bytes.len) } else unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast("".ptr), 0) };
    if (jsIsException(u8_arr)) {
        clearPendingException(ctx);
        return dupSlice("");
    }
    defer JS_FreeValue(ctx, u8_arr);

    let dargs: [1]JSValue = [u8_arr];
    const out = unsafe { JS_Call(ctx, dec_fn, td, 1, @ptrCast(&dargs)) };
    if (jsIsException(out)) {
        clearPendingException(ctx);
        return dupSlice("");
    }
    defer JS_FreeValue(ctx, out);

    if (decoded := jsValToOwnedSlice(ctx, out)) {
        return decoded;
    }
    return dupSlice("");
}

@c fn qjs_xhr_on_fetch_buf(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const xhr_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(xhr_obj, g_xhr_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.aborted || (magic != 0 && @as(u32, @intCast(magic)) != d.send_gen)) return jsUndefined();

    if (std.mem.eql(u8, d.response_type, "arraybuffer")) {
        xhrClearTimeoutTimer(ctx, d);
        d.ready_state = 3;
        xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
        if (d.aborted) return jsUndefined();

        freeSlice(d.response_text);
        d.response_text = dupSlice("");
        JS_FreeValue(ctx, d.response_val);
        d.response_val = if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();

        d.sent_flag = false;
        d.ready_state = 4;
        xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
        xhrEmit(ctx, xhr_obj, d, "load", 4);
        xhrEmit(ctx, xhr_obj, d, "loadend", 6);
        return jsUndefined();
    }

    let ab_size: usize = 0;
    let bytes: []const u8 = "";
    if (argc >= 1) {
        const ab_ptr = unsafe { JS_GetArrayBuffer(ctx, &ab_size, argv[0]) };
        if (ab_ptr != null && ab_size > 0) {
            bytes = unsafe { ab_ptr.?[0..ab_size] };
        }
    }
    if (std.mem.eql(u8, d.response_type, "blob") || std.mem.eql(u8, d.response_type, "json")) {
        finalizeXhrTextResponse(ctx, xhr_obj, d, bytes);
        return jsUndefined();
    }
    const decoded = xhrDecodeResponseBytes(ctx, d, bytes);
    defer freeSlice(decoded);
    finalizeXhrTextResponse(ctx, xhr_obj, d, decoded);
    return jsUndefined();
}

@c fn qjs_xhr_on_fetch_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const xhr_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(xhr_obj, g_xhr_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.aborted || (magic != 0 && @as(u32, @intCast(magic)) != d.send_gen)) return jsUndefined();

    if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) {
        if (txt := jsValToOwnedSlice(ctx, unsafe { argv[0] })) {
            finalizeXhrTextResponse(ctx, xhr_obj, d, txt);
            freeSlice(txt);
            return jsUndefined();
        }
    }
    finalizeXhrTextResponse(ctx, xhr_obj, d, "");
    return jsUndefined();
}

@c fn qjs_xhr_on_fetch_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const xhr_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(xhr_obj, g_xhr_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.aborted || (magic != 0 && @as(u32, @intCast(magic)) != d.send_gen)) return jsUndefined();

    xhrClearTimeoutTimer(ctx, d);
    d.sent_flag = false;
    d.status = 0;
    freeSlice(d.status_text);
    d.status_text = dupSlice("");
    freeHeaderList(&d.resp_headers);
    d.resp_headers = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);

    d.ready_state = 4;
    xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
    xhrEmit(ctx, xhr_obj, d, "error", 3);
    xhrEmit(ctx, xhr_obj, d, "loadend", 6);
    return jsUndefined();
}

@c fn qjs_xhr_on_fetch_resp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const xhr_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(xhr_obj, g_xhr_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.aborted || (magic != 0 && @as(u32, @intCast(magic)) != d.send_gen)) return jsUndefined();
    if (argc < 1) return jsUndefined();
    const resp = unsafe { argv[0] };

    const type_val = unsafe { JS_GetPropertyStr(ctx, resp, "type") };
    let is_err_resp = false;
    if (!jsIsUndefined(type_val) && !jsIsNull(type_val) && !jsIsException(type_val)) {
        if (t := jsValToOwnedSlice(ctx, type_val)) {
            if (std.mem.eql(u8, t, "opaque") || std.mem.eql(u8, t, "opaqueredirect") || std.mem.eql(u8, t, "error")) {
                is_err_resp = true;
            }
            freeSlice(t);
        }
    }
    if (jsIsException(type_val)) clearPendingException(ctx) else JS_FreeValue(ctx, type_val);
    if (is_err_resp) {
        return qjs_xhr_on_fetch_err(ctx, this_val, 0, argv, magic, func_data);
    }

    const st_val = unsafe { JS_GetPropertyStr(ctx, resp, "status") };
    let st_i32: i32 = 200;
    if (!jsIsUndefined(st_val) && !jsIsException(st_val)) {
        * = JS_ToInt32(ctx, &st_i32, st_val);
    }
    if (jsIsException(st_val)) clearPendingException(ctx) else JS_FreeValue(ctx, st_val);
    d.status = if (st_i32 > 0) @as(u32, st_i32) else 200;

    const st_txt_val = unsafe { JS_GetPropertyStr(ctx, resp, "statusText") };
    if (!jsIsUndefined(st_txt_val) && !jsIsNull(st_txt_val) && !jsIsException(st_txt_val)) {
        if (s := jsValToOwnedSlice(ctx, st_txt_val)) {
            freeSlice(d.status_text);
            d.status_text = s;
        }
    } else {
        freeSlice(d.status_text);
        d.status_text = dupSlice("OK");
    }
    if (jsIsException(st_txt_val)) clearPendingException(ctx) else JS_FreeValue(ctx, st_txt_val);

    const url_val = unsafe { JS_GetPropertyStr(ctx, resp, "url") };
    if (!jsIsUndefined(url_val) && !jsIsNull(url_val) && !jsIsException(url_val)) {
        if (u := jsValToOwnedSlice(ctx, url_val)) {
            freeSlice(d.response_url);
            if (u.len > 0) {
                d.response_url = u;
            } else {
                freeSlice(u);
                d.response_url = dupSlice(d.url);
            }
        }
    } else {
        freeSlice(d.response_url);
        d.response_url = dupSlice(d.url);
    }
    if (jsIsException(url_val)) clearPendingException(ctx) else JS_FreeValue(ctx, url_val);

    const headers_obj = unsafe { JS_GetPropertyStr(ctx, resp, "headers") };
    if (!jsIsUndefined(headers_obj) && !jsIsNull(headers_obj) && !jsIsException(headers_obj)) {
        const fe_fn = unsafe { JS_GetPropertyStr(ctx, headers_obj, "forEach") };
        if (JS_IsFunction(ctx, fe_fn)) {
            let fdata: [1]JSValue = [xhr_obj];
            const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_header_foreach_cb, "hdrCb", 2, 0, 1, @ptrCast(&fdata)) };
            let fe_args: [1]JSValue = [cb];
            const fe_res = unsafe { JS_Call(ctx, fe_fn, headers_obj, 1, @ptrCast(&fe_args)) };
            JS_FreeValue(ctx, cb);
            if (jsIsException(fe_res)) clearPendingException(ctx) else JS_FreeValue(ctx, fe_res);
        }
        if (jsIsException(fe_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, fe_fn);
    }
    if (jsIsException(headers_obj)) clearPendingException(ctx) else JS_FreeValue(ctx, headers_obj);

    d.ready_state = 2;
    xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
    if (d.aborted) return jsUndefined();

    const ab_fn = unsafe { JS_GetPropertyStr(ctx, resp, "arrayBuffer") };
    if (JS_IsFunction(ctx, ab_fn)) {
        const p = unsafe { JS_Call(ctx, ab_fn, resp, 0, @ptrCast(&xhr_obj)) };
        JS_FreeValue(ctx, ab_fn);
        if (!jsIsException(p)) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            if (JS_IsFunction(ctx, then_fn)) {
                let fdata: [1]JSValue = [xhr_obj];
                const gen_i32 = @as(i32, @intCast(d.send_gen));
                const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_fetch_buf, "xhrBuf", 1, gen_i32, 1, @ptrCast(&fdata)) };
                const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_fetch_err, "xhrErr", 1, gen_i32, 1, @ptrCast(&fdata)) };
                let t_args: [2]JSValue = [on_ok, on_err];
                const pr = unsafe { JS_Call(ctx, then_fn, p, 2, @ptrCast(&t_args)) };
                JS_FreeValue(ctx, on_ok);
                JS_FreeValue(ctx, on_err);
                if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
            }
            if (jsIsException(then_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, p);
            return jsUndefined();
        } else {
            clearPendingException(ctx);
        }
    } else {
        if (jsIsException(ab_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, ab_fn);
    }

    const txt_fn = unsafe { JS_GetPropertyStr(ctx, resp, "text") };
    if (JS_IsFunction(ctx, txt_fn)) {
        const p = unsafe { JS_Call(ctx, txt_fn, resp, 0, @ptrCast(&xhr_obj)) };
        JS_FreeValue(ctx, txt_fn);
        if (!jsIsException(p)) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            if (JS_IsFunction(ctx, then_fn)) {
                let fdata: [1]JSValue = [xhr_obj];
                const gen_i32 = @as(i32, @intCast(d.send_gen));
                const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_fetch_text, "xhrTxt", 1, gen_i32, 1, @ptrCast(&fdata)) };
                const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_fetch_err, "xhrErr", 1, gen_i32, 1, @ptrCast(&fdata)) };
                let t_args: [2]JSValue = [on_ok, on_err];
                const pr = unsafe { JS_Call(ctx, then_fn, p, 2, @ptrCast(&t_args)) };
                JS_FreeValue(ctx, on_ok);
                JS_FreeValue(ctx, on_err);
                if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
            }
            if (jsIsException(then_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, p);
        } else {
            clearPendingException(ctx);
        }
    } else {
        if (jsIsException(txt_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, txt_fn);
    }
    return jsUndefined();
}

struct XhrBlobBody {
    bytes: []u8,
    mime: []u8,
}

fn xhrExtractBlobBody(ctx: *JSContext, body_arg: JSValue): XhrBlobBody? {
    if (jsIsUndefined(body_arg) || jsIsNull(body_arg) || body_arg.tag != JS_TAG_OBJECT) return null;
    const payload = encodeBlobToPayloadJS(ctx, body_arg);
    if (jsIsUndefined(payload) || jsIsNull(payload) || jsIsException(payload) || payload.tag != JS_TAG_OBJECT) {
        if (jsIsException(payload)) clearPendingException(ctx) else JS_FreeValue(ctx, payload);
        return null;
    }
    defer JS_FreeValue(ctx, payload);

    let mime_out: []u8 = dupSlice("");
    const mime_val = unsafe { JS_GetPropertyStr(ctx, payload, "t") };
    if (mime_val.tag == JS_TAG_STRING) {
        if (ms := jsValToOwnedSlice(ctx, mime_val)) {
            freeSlice(mime_out);
            mime_out = ms;
        }
    }
    JS_FreeValue(ctx, mime_val);

    const arr = unsafe { JS_GetPropertyStr(ctx, payload, "d") };
    defer JS_FreeValue(ctx, arr);
    if (arr.tag != JS_TAG_OBJECT) {
        return XhrBlobBody{ bytes: dupSlice(""), mime: mime_out };
    }
    const len_val = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    let arr_len_i32: i32 = 0;
    if (!jsIsUndefined(len_val) && !jsIsException(len_val)) {
        * = JS_ToInt32(ctx, &arr_len_i32, len_val);
    }
    if (jsIsException(len_val)) clearPendingException(ctx) else JS_FreeValue(ctx, len_val);
    if (arr_len_i32 <= 0) {
        return XhrBlobBody{ bytes: dupSlice(""), mime: mime_out };
    }
    const n: usize = @intCast(arr_len_i32);
    let out_ob = OwnedBytes.init(std.heap.c_allocator);
    defer out_ob.deinit();
    out_ob.reserve(n) catch return XhrBlobBody{ bytes: dupSlice(""), mime: mime_out };
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i)));
        let bv: i32 = 0;
        * = JS_ToInt32(ctx, &bv, el);
        JS_FreeValue(ctx, el);
        out_ob.appendByte(@as(u8, @intCast(bv & 0xff))) catch return XhrBlobBody{ bytes: dupSlice(""), mime: mime_out };
    }
    const out = out_ob.toOwnedSlice() catch return XhrBlobBody{ bytes: dupSlice(""), mime: mime_out };
    return XhrBlobBody{ bytes: out, mime: mime_out };
}

fn handleSyncXhr(ctx: *JSContext, xhr_obj: JSValue, d: *XhrData, sync_fn: JSValue, body_arg: JSValue): bool {
    let ser_body = jsNewString(ctx, "");
    let blob_mime_sync: []u8 = dupSlice("");
    defer freeSlice(blob_mime_sync);
    if (!jsIsUndefined(body_arg) && !jsIsNull(body_arg) &&
        !std.mem.eql(u8, d.method, "GET") && !std.mem.eql(u8, d.method, "HEAD"))
    {
        if (blob_res := xhrExtractBlobBody(ctx, body_arg)) {
            const blob_bytes = blob_res.bytes;
            defer freeSlice(blob_bytes);
            freeSlice(blob_mime_sync);
            blob_mime_sync = blob_res.mime;
            JS_FreeValue(ctx, ser_body);
            ser_body = if (blob_bytes.len > 0)
                unsafe { JS_NewStringLen(ctx, @ptrCast(blob_bytes.ptr), blob_bytes.len) }
            else
                jsNewString(ctx, "");
        } else {
            let byte_off: usize = 0;
            let byte_len: usize = 0;
            let bpe: usize = 0;
            const ta_buf = JS_GetTypedArrayBuffer(ctx, body_arg, &byte_off, &byte_len, &bpe);
            if (!jsIsException(ta_buf)) {
                let ab_size: usize = 0;
                const ab_ptr = JS_GetArrayBuffer(ctx, &ab_size, ta_buf);
                if (ab_ptr != null && byte_off + byte_len <= ab_size) {
                    const slice_ptr = unsafe { ab_ptr.? + byte_off };
                    JS_FreeValue(ctx, ser_body);
                    ser_body = unsafe { JS_NewStringLen(ctx, @ptrCast(slice_ptr), byte_len) };
                }
                JS_FreeValue(ctx, ta_buf);
            } else {
                clearPendingException(ctx);
                let ab_size: usize = 0;
                const ab_ptr = JS_GetArrayBuffer(ctx, &ab_size, body_arg);
                if (ab_ptr != null) {
                    JS_FreeValue(ctx, ser_body);
                    ser_body = unsafe { JS_NewStringLen(ctx, @ptrCast(ab_ptr.?), ab_size) };
                } else {
                    if (b_s := jsValToOwnedSlice(ctx, body_arg)) {
                        JS_FreeValue(ctx, ser_body);
                        ser_body = newJsStr(ctx, b_s);
                        freeSlice(b_s);
                    }
                }
            }
        }
    }
    defer JS_FreeValue(ctx, ser_body);

    let req_ct: []const u8 = "";
    if (ct := findHeaderValue(&d.req_headers, "content-type")) {
        req_ct = ct;
    } else if (blob_mime_sync.len > 0) {
        req_ct = blob_mime_sync;
    }
    const hdr_obj = JS_NewObject(ctx);
    let hi: usize = 0;
    while (hi < d.req_headers.items.len) : (hi += 1) {
        const kv = d.req_headers.items[hi];
        let key_c = OwnedBytes.init(std.heap.c_allocator);
        defer key_c.deinit();
        key_c.appendSlice(kv.name) catch continue;
        key_c.appendByte(0) catch continue;
        unsafe { * = JS_SetPropertyStr(ctx, hdr_obj, @ptrCast(key_c.items.ptr), newJsStr(ctx, kv.value)); }
    }
    const hdr_json = JS_JSONStringify(ctx, hdr_obj, jsUndefined(), jsUndefined());
    JS_FreeValue(ctx, hdr_obj);
    defer JS_FreeValue(ctx, hdr_json);

    const url_js = newJsStr(ctx, d.url);
    const method_js = newJsStr(ctx, d.method);
    const ct_js = newJsStr(ctx, req_ct);
    const global = JS_GetGlobalObject(ctx);
    let s_args: [5]JSValue = [url_js, method_js, ser_body, ct_js, hdr_json];
    const raw_res = unsafe { JS_Call(ctx, sync_fn, global, 5, @ptrCast(&s_args)) };
    JS_FreeValue(ctx, url_js);
    JS_FreeValue(ctx, method_js);
    JS_FreeValue(ctx, ct_js);
    JS_FreeValue(ctx, global);

    if (jsIsException(raw_res)) {
        clearPendingException(ctx);
        d.status = 0;
        freeSlice(d.status_text);
        d.status_text = dupSlice("");
        d.ready_state = 4;
        xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
        xhrEmit(ctx, xhr_obj, d, "error", 3);
        xhrEmit(ctx, xhr_obj, d, "loadend", 6);
        return true;
    }
    defer JS_FreeValue(ctx, raw_res);
    if (d.aborted) return true;

    let parsed = jsNull();
    if (!jsIsNull(raw_res) && !jsIsUndefined(raw_res)) {
        if (raw_s := jsValToOwnedSlice(ctx, raw_res)) {
            defer freeSlice(raw_s);
            let cbuf = OwnedBytes.init(std.heap.c_allocator);
            defer cbuf.deinit();
            cbuf.appendSlice(raw_s) catch return false;
            cbuf.appendByte(0) catch return false;
            parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(cbuf.items.ptr), raw_s.len, "<sync_xhr>") };
            if (jsIsException(parsed)) {
                clearPendingException(ctx);
                parsed = jsNull();
            }
        }
    }
    defer JS_FreeValue(ctx, parsed);

    if (jsIsNull(parsed) || parsed.tag != JS_TAG_OBJECT) {
        d.status = 0;
        freeSlice(d.status_text);
        d.status_text = dupSlice("");
        d.ready_state = 4;
        xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
        xhrEmit(ctx, xhr_obj, d, "error", 3);
        xhrEmit(ctx, xhr_obj, d, "loadend", 6);
        return true;
    }

    const st_val = unsafe { JS_GetPropertyStr(ctx, parsed, "status") };
    let st_i32: i32 = 0;
    if (!jsIsUndefined(st_val) && !jsIsException(st_val)) * = JS_ToInt32(ctx, &st_i32, st_val);
    if (jsIsException(st_val)) clearPendingException(ctx) else JS_FreeValue(ctx, st_val);
    d.status = if (st_i32 > 0) @as(u32, st_i32) else 0;

    const stt_val = unsafe { JS_GetPropertyStr(ctx, parsed, "statusText") };
    if (!jsIsUndefined(stt_val) && !jsIsNull(stt_val) && !jsIsException(stt_val)) {
        if (s := jsValToOwnedSlice(ctx, stt_val)) {
            freeSlice(d.status_text);
            d.status_text = s;
        }
    }
    if (jsIsException(stt_val)) clearPendingException(ctx) else JS_FreeValue(ctx, stt_val);

    const url_v = unsafe { JS_GetPropertyStr(ctx, parsed, "url") };
    if (!jsIsUndefined(url_v) && !jsIsNull(url_v) && !jsIsException(url_v)) {
        if (u := jsValToOwnedSlice(ctx, url_v)) {
            freeSlice(d.response_url);
            if (u.len > 0) {
                d.response_url = u;
            } else {
                freeSlice(u);
                d.response_url = dupSlice(d.url);
            }
        }
    } else {
        freeSlice(d.response_url);
        d.response_url = dupSlice(d.url);
    }
    if (jsIsException(url_v)) clearPendingException(ctx) else JS_FreeValue(ctx, url_v);

    // Populate response headers from sync XHR result, applying basic/cors filtering
    freeHeaderList(&d.resp_headers);
    d.resp_headers = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
    let tao_allowed = false;
    const sync_hdrs_obj = unsafe { JS_GetPropertyStr(ctx, parsed, "headers") };
    if (!jsIsUndefined(sync_hdrs_obj) && !jsIsNull(sync_hdrs_obj) && !jsIsException(sync_hdrs_obj) && sync_hdrs_obj.tag == JS_TAG_OBJECT) {
        let doc_href_s: []u8 = "";
        let doc_origin_s: []u8 = "";
        defer freeSlice(doc_origin_s);
        const sync_owner = unsafe { JS_GetPropertyStr(ctx, xhr_obj, "_ownerWindow") };
        const g_obj = if (sync_owner.tag == JS_TAG_OBJECT) sync_owner else JS_GetGlobalObject(ctx);
        if (sync_owner.tag != JS_TAG_OBJECT) JS_FreeValue(ctx, sync_owner);
        const loc_obj = unsafe { JS_GetPropertyStr(ctx, g_obj, "location") };
        if (loc_obj.tag == JS_TAG_OBJECT) {
            const href_v = unsafe { JS_GetPropertyStr(ctx, loc_obj, "href") };
            if (href_s := jsValToOwnedSlice(ctx, href_v)) doc_href_s = href_s;
            JS_FreeValue(ctx, href_v);
            const orig_v = unsafe { JS_GetPropertyStr(ctx, loc_obj, "origin") };
            if (orig_s := jsValToOwnedSlice(ctx, orig_v)) doc_origin_s = orig_s;
            JS_FreeValue(ctx, orig_v);
        }
        JS_FreeValue(ctx, loc_obj);
        JS_FreeValue(ctx, g_obj);

        const sync_is_cross = if (doc_origin_s.len == 0 || std.mem.eql(u8, doc_origin_s, "null")) true else isCrossOrigin(if (doc_href_s.len > 0) doc_href_s else doc_origin_s, d.response_url);
        freeSlice(doc_href_s);

        let raw_list = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
        let ptab: ([*]JSPropertyEnum)? = null;
        let plen: u32 = 0;
        const rc = unsafe { JS_GetOwnPropertyNames(ctx, &ptab, &plen, sync_hdrs_obj, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) };
        if (rc == 0 && ptab != null) {
            let pi: u32 = 0;
            while (pi < plen) : (pi += 1) {
                const atom = unsafe { ptab.?[pi].atom };
                let klen: usize = 0;
                const kc = unsafe { JS_AtomToCStringLen(ctx, &klen, atom) };
                if (kc != null) {
                    const k_slice = unsafe { kc.?[0..klen] };
                    const prop_v = unsafe { JS_GetProperty(ctx, sync_hdrs_obj, atom) };
                    if (v_s := jsValToOwnedSlice(ctx, prop_v)) {
                        const lower_k = asciiLowerSlice(k_slice);
                        setOrAppendHeader(&raw_list, lower_k, v_s);
                        freeSlice(lower_k);
                        freeSlice(v_s);
                    }
                    JS_FreeValue(ctx, prop_v);
                    unsafe { JS_FreeCString(ctx, kc); }
                }
            }
            unsafe { JS_FreePropertyEnum(ctx, ptab, plen); }
        }

        if (tao_hdr := findHeaderValue(&raw_list, "timing-allow-origin")) {
            tao_allowed = xhrIsTaoHeaderAllowed(doc_origin_s, tao_hdr);
        }

        const expose_hdr = if (sync_is_cross) (findHeaderValue(&raw_list, "access-control-expose-headers") ?? "") else "";
        for (kv of raw_list.items) {
            if (isForbiddenResponseHeader(kv.name)) continue;
            if (sync_is_cross && !isCorsExposedHeaderName(expose_hdr, kv.name, d.with_credentials)) continue;
            setOrAppendHeader(&d.resp_headers, kv.name, kv.value);
        }
        freeHeaderList(&raw_list);
    }
    if (jsIsException(sync_hdrs_obj)) clearPendingException(ctx) else JS_FreeValue(ctx, sync_hdrs_obj);

    d.ready_state = 2;
    xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
    if (d.aborted) return true;

    const b64_val = unsafe { JS_GetPropertyStr(ctx, parsed, "bodyBase64") };
    defer JS_FreeValue(ctx, b64_val);
    let body_bytes: []u8 = "";
    defer freeSlice(body_bytes);
    if (!jsIsUndefined(b64_val) && !jsIsNull(b64_val) && !jsIsException(b64_val)) {
        if (b64_s := jsValToOwnedSlice(ctx, b64_val)) {
            defer freeSlice(b64_s);
            const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
            if (dec_len > 0) {
                let dec_ob = OwnedBytes.init(std.heap.c_allocator);
                defer dec_ob.deinit();
                dec_ob.reserve(dec_len) catch {};
                if (dec_ob.buf.len >= dec_len) {
                    * = std.base64.standard.Decoder.decode(dec_ob.buf[0..dec_len], b64_s) catch {};
                    dec_ob.len = dec_len;
                    dec_ob.items = dec_ob.buf[0..dec_len];
                    body_bytes = dec_ob.toOwnedSlice() catch "";
                }
            }
        }
    }

    if (d.status > 0) {
        const skip_rt_v = unsafe { JS_GetPropertyStr(ctx, xhr_obj, "_capsurf_skip_rt") };
        const skip_rt = jsToBool(ctx, skip_rt_v);
        JS_FreeValue(ctx, skip_rt_v);
        if (!skip_rt) {
            const had_redir = (d.response_url.len > 0 && !std.mem.eql(u8, d.response_url, d.url));
            const rt_url = if (had_redir) d.url else (if (d.response_url.len > 0) d.response_url else d.url);
            const rt_owner = unsafe { JS_GetPropertyStr(ctx, xhr_obj, "_ownerWindow") };
            defer JS_FreeValue(ctx, rt_owner);
            recordResourceTimingForWindowTaoStatusRedirect(ctx, rt_owner, rt_url, "xmlhttprequest", 0, tao_allowed, d.status, had_redir);
        }
    }

    if (std.mem.eql(u8, d.response_type, "arraybuffer") ||
        std.mem.eql(u8, d.response_type, "blob") ||
        std.mem.eql(u8, d.response_type, "json"))
    {
        finalizeXhrTextResponse(ctx, xhr_obj, d, body_bytes);
    } else {
        const decoded = xhrDecodeResponseBytes(ctx, d, body_bytes);
        defer freeSlice(decoded);
        finalizeXhrTextResponse(ctx, xhr_obj, d, decoded);
    }
    return true;
}

fn swReadControllerWidFromObj(ctx: *JSContext, obj: JSValue): i32 {
    if (obj.tag != JS_TAG_OBJECT || jsIsNull(obj)) return 0;

    let sw_wid: i32 = 0;
    const cwid_v = unsafe { JS_GetPropertyStr(ctx, obj, "__capsurf_sw_controller_wid") };
    if (jsIsException(cwid_v)) {
        clearPendingException(ctx);
    } else {
        if (!jsIsUndefined(cwid_v) && !jsIsNull(cwid_v)) {
            let cwid_f: f64 = 0.0;
            if (JS_ToFloat64(ctx, &cwid_f, cwid_v) == 0 && cwid_f > 0.0) {
                sw_wid = @as(i32, @intFromFloat(cwid_f));
            }
        }
        JS_FreeValue(ctx, cwid_v);
    }
    if (sw_wid > 0) return sw_wid;

    const nav_v = unsafe { JS_GetPropertyStr(ctx, obj, "navigator") };
    if (jsIsException(nav_v)) {
        clearPendingException(ctx);
    } else {
        if (nav_v.tag == JS_TAG_OBJECT && !jsIsNull(nav_v)) {
            const swc_v = unsafe { JS_GetPropertyStr(ctx, nav_v, "serviceWorker") };
            if (jsIsException(swc_v)) {
                clearPendingException(ctx);
            } else {
                if (swc_v.tag == JS_TAG_OBJECT && !jsIsNull(swc_v)) {
                    const ctrl_v = unsafe { JS_GetPropertyStr(ctx, swc_v, "controller") };
                    if (jsIsException(ctrl_v)) {
                        clearPendingException(ctx);
                    } else {
                        if (ctrl_v.tag == JS_TAG_OBJECT && !jsIsNull(ctrl_v)) {
                            const wid_v = unsafe { JS_GetPropertyStr(ctx, ctrl_v, "_sw_worker_id") };
                            if (jsIsException(wid_v)) {
                                clearPendingException(ctx);
                            } else {
                                if (!jsIsUndefined(wid_v) && !jsIsNull(wid_v)) {
                                    let wid_f: f64 = 0.0;
                                    if (JS_ToFloat64(ctx, &wid_f, wid_v) == 0 && wid_f > 0.0) {
                                        sw_wid = @as(i32, @intFromFloat(wid_f));
                                    }
                                }
                                JS_FreeValue(ctx, wid_v);
                            }
                        }
                        JS_FreeValue(ctx, ctrl_v);
                    }
                }
                JS_FreeValue(ctx, swc_v);
            }
        }
        JS_FreeValue(ctx, nav_v);
    }
    return sw_wid;
}

fn handleSyncXhrViaServiceWorker(ctx: *JSContext, xhr_obj: JSValue, d: *XhrData, global: JSValue): bool {
    let owner_win = unsafe { JS_GetPropertyStr(ctx, xhr_obj, "_ownerWindow") };
    let has_owner_win = false;
    if (jsIsException(owner_win)) {
        clearPendingException(ctx);
        owner_win = jsUndefined();
    } else if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
        has_owner_win = true;
    }
    defer JS_FreeValue(ctx, owner_win);

    let sw_wid: i32 = 0;
    if (has_owner_win) {
        sw_wid = swReadControllerWidFromObj(ctx, owner_win);
    }
    if (sw_wid <= 0) {
        sw_wid = swReadControllerWidFromObj(ctx, global);
    }
    if (sw_wid <= 0) {
        const find_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_find_controller_for_url") };
        if (jsIsException(find_fn)) {
            clearPendingException(ctx);
        } else {
            defer JS_FreeValue(ctx, find_fn);
            if (JS_IsFunction(ctx, find_fn)) {
                let lookup_url_v = jsUndefined();
                let has_lookup_url = false;
                if (has_owner_win) {
                    const loc_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "location") };
                    if (jsIsException(loc_v)) {
                        clearPendingException(ctx);
                    } else {
                        if (loc_v.tag == JS_TAG_OBJECT && !jsIsNull(loc_v)) {
                            const lh_v = unsafe { JS_GetPropertyStr(ctx, loc_v, "href") };
                            if (jsIsException(lh_v)) {
                                clearPendingException(ctx);
                            } else {
                                if (lh_v.tag == JS_TAG_STRING) {
                                    if (lh_s := jsValToOwnedSlice(ctx, lh_v)) {
                                        if (lh_s.len > 0) {
                                            lookup_url_v = newJsStr(ctx, lh_s);
                                            has_lookup_url = true;
                                        }
                                        freeSlice(lh_s);
                                    }
                                }
                                JS_FreeValue(ctx, lh_v);
                            }
                        }
                        JS_FreeValue(ctx, loc_v);
                    }
                }
                if (!has_lookup_url) {
                    lookup_url_v = newJsStr(ctx, d.url);
                }
                let fargs: [1]JSValue = [lookup_url_v];
                const wid_v = unsafe { JS_Call(ctx, find_fn, global, 1, @ptrCast(&fargs[0])) };
                JS_FreeValue(ctx, fargs[0]);
                if (jsIsException(wid_v)) {
                    clearPendingException(ctx);
                } else {
                    * = JS_ToInt32(ctx, &sw_wid, wid_v);
                    JS_FreeValue(ctx, wid_v);
                }
            }
        }
    }
    if (sw_wid <= 0) return false;

    const sw_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_host_fetch") };
    if (jsIsException(sw_fn)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, sw_fn);
    if (!JS_IsFunction(ctx, sw_fn)) return false;

    const hdr_obj = JS_NewObject(ctx);
    let hi: usize = 0;
    while (hi < d.req_headers.items.len) : (hi += 1) {
        const kv = d.req_headers.items[hi];
        let key_c = OwnedBytes.init(std.heap.c_allocator);
        defer key_c.deinit();
        key_c.appendSlice(kv.name) catch continue;
        key_c.appendByte(0) catch continue;
        unsafe { * = JS_SetPropertyStr(ctx, hdr_obj, @ptrCast(key_c.items.ptr), newJsStr(ctx, kv.value)); }
    }
    let hdrs_json = JS_JSONStringify(ctx, hdr_obj, jsUndefined(), jsUndefined());
    JS_FreeValue(ctx, hdr_obj);
    if (jsIsException(hdrs_json)) {
        clearPendingException(ctx);
        hdrs_json = newJsStr(ctx, "{}");
    } else if (hdrs_json.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, hdrs_json);
        hdrs_json = newJsStr(ctx, "{}");
    }

    let cid_v = jsUndefined();
    let has_cid = false;
    if (has_owner_win) {
        const wcid_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_client_id") };
        if (jsIsException(wcid_v)) {
            clearPendingException(ctx);
        } else {
            if (wcid_v.tag == JS_TAG_STRING) {
                if (wcid_s := jsValToOwnedSlice(ctx, wcid_v)) {
                    if (wcid_s.len > 0) {
                        cid_v = newJsStr(ctx, wcid_s);
                        has_cid = true;
                    }
                    freeSlice(wcid_s);
                }
            }
            JS_FreeValue(ctx, wcid_v);
        }
    }
    if (!has_cid) {
        const gcid_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_client_id") };
        if (jsIsException(gcid_v)) {
            clearPendingException(ctx);
        } else if (gcid_v.tag == JS_TAG_STRING) {
            cid_v = gcid_v;
            has_cid = true;
        } else {
            JS_FreeValue(ctx, gcid_v);
        }
    }
    if (!has_cid) {
        cid_v = newJsStr(ctx, "");
    }

    const opts_json_s: []const u8 = if (d.with_credentials)
        "{\"mode\":\"cors\",\"credentials\":\"include\",\"destination\":\"\"}"
    else
        "{\"mode\":\"cors\",\"credentials\":\"same-origin\",\"destination\":\"\"}";
    const url_v = newJsStr(ctx, d.url);
    const method_v = newJsStr(ctx, d.method);
    const opts_v = newJsStr(ctx, opts_json_s);
    let sw_args: [6]JSValue = [jsInt(sw_wid), url_v, method_v, hdrs_json, cid_v, opts_v];
    const sw_prom = unsafe { JS_Call(ctx, sw_fn, global, 6, @ptrCast(&sw_args[0])) };
    JS_FreeValue(ctx, url_v);
    JS_FreeValue(ctx, method_v);
    JS_FreeValue(ctx, hdrs_json);
    JS_FreeValue(ctx, cid_v);
    JS_FreeValue(ctx, opts_v);
    if (jsIsException(sw_prom)) {
        clearPendingException(ctx);
        return false;
    }
    if (sw_prom.tag != JS_TAG_OBJECT || jsIsNull(sw_prom)) {
        JS_FreeValue(ctx, sw_prom);
        return false;
    }
    defer JS_FreeValue(ctx, sw_prom);

    const rt = JS_GetRuntime(ctx);
    let limit: i32 = 2000;
    while (JS_PromiseState(ctx, sw_prom) == 0 && limit > 0) : (limit -= 1) {
        let pctx: (*JSContext)? = null;
        const rc = JS_ExecutePendingJob(rt, &pctx);
        if (rc < 0) {
            if (pc := pctx) {
                JS_FreeValue(pc, JS_GetException(pc));
            }
            break;
        }
        if (rc == 0) break;
    }
    if (JS_PromiseState(ctx, sw_prom) != 1) return false;

    const res = JS_PromiseResult(ctx, sw_prom);
    defer JS_FreeValue(ctx, res);
    if (res.tag != JS_TAG_OBJECT || jsIsNull(res)) return false;

    const resp_v = unsafe { JS_GetPropertyStr(ctx, res, "responded") };
    if (jsIsException(resp_v)) {
        clearPendingException(ctx);
        return false;
    }
    const responded = jsToBool(ctx, resp_v);
    JS_FreeValue(ctx, resp_v);
    if (!responded) return false;

    const err_v = unsafe { JS_GetPropertyStr(ctx, res, "error") };
    if (jsIsException(err_v)) {
        clearPendingException(ctx);
    } else {
        const has_err = (err_v.tag == JS_TAG_STRING);
        JS_FreeValue(ctx, err_v);
        if (has_err) {
            d.status = 0;
            freeSlice(d.status_text);
            d.status_text = dupSlice("");
            d.ready_state = 4;
            xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
            xhrEmit(ctx, xhr_obj, d, "error", 3);
            xhrEmit(ctx, xhr_obj, d, "loadend", 6);
            return true;
        }
    }

    const st_val = unsafe { JS_GetPropertyStr(ctx, res, "status") };
    let st_i32: i32 = 0;
    if (jsIsException(st_val)) {
        clearPendingException(ctx);
    } else {
        if (!jsIsUndefined(st_val) && !jsIsNull(st_val)) * = JS_ToInt32(ctx, &st_i32, st_val);
        JS_FreeValue(ctx, st_val);
    }
    d.status = if (st_i32 > 0) @as(u32, st_i32) else 0;

    freeSlice(d.status_text);
    d.status_text = dupSlice("");
    const stt_val = unsafe { JS_GetPropertyStr(ctx, res, "statusText") };
    if (jsIsException(stt_val)) {
        clearPendingException(ctx);
    } else {
        if (!jsIsUndefined(stt_val) && !jsIsNull(stt_val)) {
            if (s := jsValToOwnedSlice(ctx, stt_val)) {
                freeSlice(d.status_text);
                d.status_text = s;
            }
        }
        JS_FreeValue(ctx, stt_val);
    }

    freeSlice(d.response_url);
    d.response_url = dupSlice(d.url);
    const url_v2 = unsafe { JS_GetPropertyStr(ctx, res, "url") };
    if (jsIsException(url_v2)) {
        clearPendingException(ctx);
    } else {
        if (!jsIsUndefined(url_v2) && !jsIsNull(url_v2)) {
            if (u := jsValToOwnedSlice(ctx, url_v2)) {
                if (u.len > 0) {
                    freeSlice(d.response_url);
                    d.response_url = u;
                } else {
                    freeSlice(u);
                }
            }
        }
        JS_FreeValue(ctx, url_v2);
    }

    freeHeaderList(&d.resp_headers);
    d.resp_headers = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
    let tao_allowed = false;
    const sync_hdrs_obj = unsafe { JS_GetPropertyStr(ctx, res, "headers") };
    if (jsIsException(sync_hdrs_obj)) {
        clearPendingException(ctx);
    } else {
        if (!jsIsUndefined(sync_hdrs_obj) && !jsIsNull(sync_hdrs_obj) && sync_hdrs_obj.tag == JS_TAG_OBJECT) {
            let doc_href_s: []u8 = "";
            let doc_origin_s: []u8 = "";
            defer freeSlice(doc_origin_s);
            const g_obj = if (has_owner_win) owner_win else global;
            const loc_obj = unsafe { JS_GetPropertyStr(ctx, g_obj, "location") };
            if (jsIsException(loc_obj)) {
                clearPendingException(ctx);
            } else {
                if (loc_obj.tag == JS_TAG_OBJECT && !jsIsNull(loc_obj)) {
                    const href_v = unsafe { JS_GetPropertyStr(ctx, loc_obj, "href") };
                    if (jsIsException(href_v)) {
                        clearPendingException(ctx);
                    } else {
                        if (href_s := jsValToOwnedSlice(ctx, href_v)) doc_href_s = href_s;
                        JS_FreeValue(ctx, href_v);
                    }
                    const orig_v = unsafe { JS_GetPropertyStr(ctx, loc_obj, "origin") };
                    if (jsIsException(orig_v)) {
                        clearPendingException(ctx);
                    } else {
                        if (orig_s := jsValToOwnedSlice(ctx, orig_v)) doc_origin_s = orig_s;
                        JS_FreeValue(ctx, orig_v);
                    }
                }
                JS_FreeValue(ctx, loc_obj);
            }

            const sync_is_cross = if (doc_origin_s.len == 0 || std.mem.eql(u8, doc_origin_s, "null")) true else isCrossOrigin(if (doc_href_s.len > 0) doc_href_s else doc_origin_s, d.response_url);
            freeSlice(doc_href_s);

            let raw_list = ManagedVec<XhrHeaderKV>.init(std.heap.c_allocator);
            let ptab: ([*]JSPropertyEnum)? = null;
            let plen: u32 = 0;
            const rc = unsafe { JS_GetOwnPropertyNames(ctx, &ptab, &plen, sync_hdrs_obj, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) };
            if (rc == 0 && ptab != null) {
                let pi: u32 = 0;
                while (pi < plen) : (pi += 1) {
                    const atom = unsafe { ptab.?[pi].atom };
                    let klen: usize = 0;
                    const kc = unsafe { JS_AtomToCStringLen(ctx, &klen, atom) };
                    if (kc != null) {
                        const k_slice = unsafe { kc.?[0..klen] };
                        const prop_v = unsafe { JS_GetProperty(ctx, sync_hdrs_obj, atom) };
                        if (jsIsException(prop_v)) {
                            clearPendingException(ctx);
                        } else {
                            if (v_s := jsValToOwnedSlice(ctx, prop_v)) {
                                const lower_k = asciiLowerSlice(k_slice);
                                setOrAppendHeader(&raw_list, lower_k, v_s);
                                freeSlice(lower_k);
                                freeSlice(v_s);
                            }
                            JS_FreeValue(ctx, prop_v);
                        }
                        unsafe { JS_FreeCString(ctx, kc); }
                    }
                }
                unsafe { JS_FreePropertyEnum(ctx, ptab, plen); }
            }

            if (tao_hdr := findHeaderValue(&raw_list, "timing-allow-origin")) {
                tao_allowed = xhrIsTaoHeaderAllowed(doc_origin_s, tao_hdr);
            }

            const expose_hdr = if (sync_is_cross) (findHeaderValue(&raw_list, "access-control-expose-headers") ?? "") else "";
            for (kv of raw_list.items) {
                if (isForbiddenResponseHeader(kv.name)) continue;
                if (sync_is_cross && !isCorsExposedHeaderName(expose_hdr, kv.name, d.with_credentials)) continue;
                setOrAppendHeader(&d.resp_headers, kv.name, kv.value);
            }
            freeHeaderList(&raw_list);
        }
        JS_FreeValue(ctx, sync_hdrs_obj);
    }

    d.ready_state = 2;
    xhrEmit(ctx, xhr_obj, d, "readystatechange", 7);
    if (d.aborted) return true;

    let body_bytes: []u8 = "";
    defer freeSlice(body_bytes);
    let got_b64 = false;
    const b64_val = unsafe { JS_GetPropertyStr(ctx, res, "bodyBase64") };
    if (jsIsException(b64_val)) {
        clearPendingException(ctx);
    } else {
        if (!jsIsUndefined(b64_val) && !jsIsNull(b64_val) && b64_val.tag == JS_TAG_STRING) {
            if (b64_s := jsValToOwnedSlice(ctx, b64_val)) {
                defer freeSlice(b64_s);
                if (b64_s.len > 0) {
                    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                    if (dec_len > 0) {
                        let dec_ob = OwnedBytes.init(std.heap.c_allocator);
                        defer dec_ob.deinit();
                        dec_ob.reserve(dec_len) catch {};
                        if (dec_ob.buf.len >= dec_len) {
                            * = std.base64.standard.Decoder.decode(dec_ob.buf[0..dec_len], b64_s) catch {};
                            dec_ob.len = dec_len;
                            dec_ob.items = dec_ob.buf[0..dec_len];
                            body_bytes = dec_ob.toOwnedSlice() catch "";
                            got_b64 = true;
                        }
                    }
                }
            }
        }
        JS_FreeValue(ctx, b64_val);
    }
    if (!got_b64) {
        const body_val = unsafe { JS_GetPropertyStr(ctx, res, "body") };
        if (jsIsException(body_val)) {
            clearPendingException(ctx);
        } else {
            if (!jsIsUndefined(body_val) && !jsIsNull(body_val) && body_val.tag == JS_TAG_STRING) {
                if (body_s := jsValToOwnedSlice(ctx, body_val)) {
                    body_bytes = body_s;
                }
            }
            JS_FreeValue(ctx, body_val);
        }
    }

    if (d.status > 0) {
        const skip_rt_v = unsafe { JS_GetPropertyStr(ctx, xhr_obj, "_capsurf_skip_rt") };
        const skip_rt = jsToBool(ctx, skip_rt_v);
        JS_FreeValue(ctx, skip_rt_v);
        if (!skip_rt) {
            const had_redir = (d.response_url.len > 0 && !std.mem.eql(u8, d.response_url, d.url));
            const rt_url = if (had_redir) d.url else (if (d.response_url.len > 0) d.response_url else d.url);
            const rt_owner = if (has_owner_win) owner_win else global;
            recordResourceTimingForWindowTaoStatusRedirect(ctx, rt_owner, rt_url, "xmlhttprequest", 0, tao_allowed, d.status, had_redir);
        }
    }

    if (std.mem.eql(u8, d.response_type, "arraybuffer") ||
        std.mem.eql(u8, d.response_type, "blob") ||
        std.mem.eql(u8, d.response_type, "json"))
    {
        finalizeXhrTextResponse(ctx, xhr_obj, d, body_bytes);
    } else {
        const decoded = xhrDecodeResponseBytes(ctx, d, body_bytes);
        defer freeSlice(decoded);
        finalizeXhrTextResponse(ctx, xhr_obj, d, decoded);
    }
    return true;
}

@c fn qjs_xhr_send(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_xhr_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*XhrData, @ptrCast(ptr.?)) };
    if (d.ready_state != 1 || d.sent_flag) {
        return throwDOMException(ctx, "Failed to execute 'send' on 'XMLHttpRequest': The object's state must be OPENED.", "InvalidStateError");
    }
    xhrClearTimeoutTimer(ctx, d);
    d.send_gen +%= 1;
    d.sent_flag = true;
    xhrEmit(ctx, this_val, d, "loadstart", 0);
    if (d.aborted) return jsUndefined();

    const body_arg = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (d.async_flag && d.timeout_ms > 0) {
        const set_timeout = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
        if (JS_IsFunction(ctx, set_timeout)) {
            let tdata: [1]JSValue = [this_val];
            const gen_i32 = @as(i32, @intCast(d.send_gen));
            const tcb = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_timeout, "xhrTimeout", 0, gen_i32, 1, @ptrCast(&tdata)) };
            let t_args: [2]JSValue = [tcb, jsInt(@as(i32, @intCast(d.timeout_ms)))];
            const tid_val = unsafe { JS_Call(ctx, set_timeout, global, 2, @ptrCast(&t_args)) };
            JS_FreeValue(ctx, tcb);
            if (!jsIsException(tid_val)) {
                let tid_i32: i32 = 0;
                if (JS_ToInt32(ctx, &tid_i32, tid_val) == 0 && tid_i32 > 0) {
                    d.timeout_timer_id = tid_i32;
                }
                JS_FreeValue(ctx, tid_val);
            } else {
                clearPendingException(ctx);
            }
        } else if (jsIsException(set_timeout)) {
            clearPendingException(ctx);
        }
        if (!jsIsException(set_timeout)) JS_FreeValue(ctx, set_timeout);
    }

    if (!d.async_flag) {
        if (handleSyncXhrViaServiceWorker(ctx, this_val, d, global)) {
            return jsUndefined();
        }
        const sync_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sync_xhr") };
        defer JS_FreeValue(ctx, sync_fn);
        if (JS_IsFunction(ctx, sync_fn)) {
            if (handleSyncXhr(ctx, this_val, d, sync_fn, body_arg)) {
                return jsUndefined();
            }
        } else if (jsIsException(sync_fn)) {
            clearPendingException(ctx);
        }
    }

    const send_owner_win = unsafe { JS_GetPropertyStr(ctx, this_val, "_ownerWindow") };
    defer JS_FreeValue(ctx, send_owner_win);
    let fetch_fn = jsUndefined();
    let fetch_this = global;
    if (send_owner_win.tag == JS_TAG_OBJECT) {
        const native_fetch = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_fetch") };
        if (JS_IsFunction(ctx, native_fetch)) {
            fetch_fn = native_fetch;
            fetch_this = send_owner_win;
        } else {
            if (jsIsException(native_fetch)) clearPendingException(ctx) else JS_FreeValue(ctx, native_fetch);
            fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "fetch") };
        }
    } else {
        fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "fetch") };
    }
    defer JS_FreeValue(ctx, fetch_fn);
    if (!JS_IsFunction(ctx, fetch_fn)) {
        d.ready_state = 4;
        xhrEmit(ctx, this_val, d, "readystatechange", 7);
        xhrEmit(ctx, this_val, d, "error", 3);
        xhrEmit(ctx, this_val, d, "loadend", 6);
        return jsUndefined();
    }

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    const hdr_obj = JS_NewObject(ctx);
    let hi: usize = 0;
    while (hi < d.req_headers.items.len) : (hi += 1) {
        const kv = d.req_headers.items[hi];
        let key_c = OwnedBytes.init(std.heap.c_allocator);
        defer key_c.deinit();
        key_c.appendSlice(kv.name) catch continue;
        key_c.appendByte(0) catch continue;
        unsafe { * = JS_SetPropertyStr(ctx, hdr_obj, @ptrCast(key_c.items.ptr), newJsStr(ctx, kv.value)); }
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "method", newJsStr(ctx, d.method));
        * = JS_SetPropertyStr(ctx, init_obj, "headers", hdr_obj);
        * = JS_SetPropertyStr(ctx, init_obj, "credentials", jsNewString(ctx, if (d.with_credentials) "include" else "same-origin"));
        * = JS_SetPropertyStr(ctx, init_obj, "_resourceType", jsNewString(ctx, "xhr"));
        * = JS_SetPropertyStr(ctx, init_obj, "_allowUrlCredentials", jsBool(true));
    }
    if (!jsIsUndefined(body_arg) && !jsIsNull(body_arg) &&
        !std.mem.eql(u8, d.method, "GET") && !std.mem.eql(u8, d.method, "HEAD"))
    {
        if (blob_res := xhrExtractBlobBody(ctx, body_arg)) {
            const blob_bytes = blob_res.bytes;
            const blob_mime_async = blob_res.mime;
            defer freeSlice(blob_bytes);
            defer freeSlice(blob_mime_async);
            const u8_body = if (blob_bytes.len > 0)
                unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(blob_bytes.ptr), blob_bytes.len) }
            else
                unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast("".ptr), 0) };
            if (!jsIsException(u8_body)) {
                unsafe { * = JS_SetPropertyStr(ctx, init_obj, "body", u8_body); }
            } else {
                clearPendingException(ctx);
            }
            if (blob_mime_async.len > 0 && findHeaderValue(&d.req_headers, "content-type") == null) {
                unsafe { * = JS_SetPropertyStr(ctx, hdr_obj, "content-type", newJsStr(ctx, blob_mime_async)); }
            }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, init_obj, "body", JS_DupValue(ctx, body_arg)); }
        }
        let up_fdata: [1]JSValue = [this_val];
        const up_gen_i32 = @as(i32, @intCast(d.send_gen));
        const on_net_up = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_network_upload, "xhrNetUpload", 1, up_gen_i32, 1, @ptrCast(&up_fdata)) };
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "_onNetworkUpload", on_net_up); }
    }

    const url_js = newJsStr(ctx, d.url);
    let f_args: [2]JSValue = [url_js, init_obj];
    const promise = unsafe { JS_Call(ctx, fetch_fn, fetch_this, 2, @ptrCast(&f_args)) };
    JS_FreeValue(ctx, url_js);
    if (jsIsException(promise)) {
        clearPendingException(ctx);
        d.ready_state = 4;
        xhrEmit(ctx, this_val, d, "readystatechange", 7);
        xhrEmit(ctx, this_val, d, "error", 3);
        xhrEmit(ctx, this_val, d, "loadend", 6);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, promise);

    const then_fn = unsafe { JS_GetPropertyStr(ctx, promise, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let fdata: [1]JSValue = [this_val];
        const gen_i32 = @as(i32, @intCast(d.send_gen));
        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_fetch_resp, "xhrResp", 1, gen_i32, 1, @ptrCast(&fdata)) };
        const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_xhr_on_fetch_err, "xhrErr", 1, gen_i32, 1, @ptrCast(&fdata)) };
        let t_args: [2]JSValue = [on_ok, on_err];
        const pr = unsafe { JS_Call(ctx, then_fn, promise, 2, @ptrCast(&t_args)) };
        JS_FreeValue(ctx, on_ok);
        JS_FreeValue(ctx, on_err);
        if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
    } else if (jsIsException(then_fn)) {
        clearPendingException(ctx);
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 3. EventSource
// ---------------------------------------------------------------------------

@c fn qjs_es_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_eventsource_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, data.onopen);
    JS_FreeValueRT(rt, data.onmessage);
    JS_FreeValueRT(rt, data.onerror);
    freeSlice(data.url);
    freeSlice(data.origin);
    freeSlice(data.last_event_id);
    // QuickJS opaque state object released by GC finalizer.
    unsafe { std.heap.c_allocator.destroy(data); }
}

@c fn qjs_es_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_eventsource_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, data.onopen, mark_func);
    JS_MarkValue(rt, data.onmessage, mark_func);
    JS_MarkValue(rt, data.onerror, mark_func);
}

fn esGetInlineHandler(d: *EventSourceData, evt_type: []const u8): JSValue {
    if (std.mem.eql(u8, evt_type, "open")) return d.onopen;
    if (std.mem.eql(u8, evt_type, "message")) return d.onmessage;
    if (std.mem.eql(u8, evt_type, "error")) return d.onerror;
    return jsNull();
}

fn esFail(ctx: *JSContext, es_obj: JSValue, d: *EventSourceData) {
    if (d.closed || d.ready_state == 2) return;
    d.ready_state = 2;
    d.closed = true;
    const evt = createEventObj(ctx, "error");
    defer JS_FreeValue(ctx, evt);
    dispatchTargetEvent(ctx, es_obj, evt, d.onerror);
}

@c fn qjs_es_on_fetch_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const es_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(es_obj, g_eventsource_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    esFail(ctx, es_obj, d);
    return jsUndefined();
}

@c fn qjs_es_on_fetch_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const es_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(es_obj, g_eventsource_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    if (d.closed || d.ready_state == 2) return jsUndefined();
    if (argc < 1 || jsIsNull(unsafe { argv[0] }) || jsIsUndefined(unsafe { argv[0] })) return jsUndefined();

    const body_opt = jsValToOwnedSlice(ctx, unsafe { argv[0] });
    if (body_opt == null) return jsUndefined();
    const body = body_opt.?;
    defer freeSlice(body);

    let parser = EventStreamParser.init();
    let out_evt: [1]ParsedEvent = [ParsedEvent{}];
    let pos: usize = 0;
    while (pos < body.len) {
        if (d.closed || d.ready_state == 2) return jsUndefined();
        let line_end = pos;
        while (line_end < body.len && body[line_end] != '\n') : (line_end += 1) {}
        const chunk_end = if (line_end < body.len) line_end + 1 else line_end;
        const n = parser.feedChunk(body[pos..chunk_end], &out_evt);
        if (n > 0) {
            const ev_info = out_evt[0];
            if (ev_info.last_event_id.len > 0) {
                freeSlice(d.last_event_id);
                d.last_event_id = dupSlice(ev_info.last_event_id);
            }
            if (ev_info.retry_ms > 0) {
                d.retry_ms = ev_info.retry_ms;
            }
            const msg_evt = createMessageEventObj(ctx, ev_info.event_type, ev_info.data, d.origin, d.last_event_id);
            dispatchTargetEvent(ctx, es_obj, msg_evt, esGetInlineHandler(d, ev_info.event_type));
            JS_FreeValue(ctx, msg_evt);
        }
        pos = chunk_end;
    }
    if (!d.closed && d.ready_state != 2 && d.reconnect_count < 8) {
        d.reconnect_count += 1;
        d.ready_state = 0;
        const delay_ms: u32 = if (d.retry_ms > 500) 500 else d.retry_ms;
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const set_timeout = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
        defer JS_FreeValue(ctx, set_timeout);
        if (JS_IsFunction(ctx, set_timeout)) {
            let fdata: [1]JSValue = [es_obj];
            const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_es_start_cb, "esStart", 0, 0, 1, @ptrCast(&fdata)) };
            let args: [2]JSValue = [cb, jsInt(@as(i32, @intCast(delay_ms)))];
            const tr = unsafe { JS_Call(ctx, set_timeout, global, 2, @ptrCast(&args)) };
            JS_FreeValue(ctx, cb);
            if (jsIsException(tr)) clearPendingException(ctx) else JS_FreeValue(ctx, tr);
        } else if (jsIsException(set_timeout)) {
            clearPendingException(ctx);
        }
    }
    return jsUndefined();
}

@c fn qjs_es_on_fetch_resp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const es_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(es_obj, g_eventsource_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    if (d.closed || d.ready_state == 2) return jsUndefined();
    if (argc < 1 || jsIsNull(unsafe { argv[0] }) || jsIsUndefined(unsafe { argv[0] })) {
        esFail(ctx, es_obj, d);
        return jsUndefined();
    }
    const resp = unsafe { argv[0] };
    const st_val = unsafe { JS_GetPropertyStr(ctx, resp, "status") };
    let st_i32: i32 = 0;
    if (!jsIsUndefined(st_val) && !jsIsException(st_val)) * = JS_ToInt32(ctx, &st_i32, st_val);
    if (jsIsException(st_val)) clearPendingException(ctx) else JS_FreeValue(ctx, st_val);
    if (st_i32 != 200) {
        esFail(ctx, es_obj, d);
        return jsUndefined();
    }

    d.ready_state = 1;
    const open_evt = createEventObj(ctx, "open");
    dispatchTargetEvent(ctx, es_obj, open_evt, d.onopen);
    JS_FreeValue(ctx, open_evt);

    const txt_fn = unsafe { JS_GetPropertyStr(ctx, resp, "text") };
    if (JS_IsFunction(ctx, txt_fn)) {
        const p = unsafe { JS_Call(ctx, txt_fn, resp, 0, @ptrCast(&es_obj)) };
        JS_FreeValue(ctx, txt_fn);
        if (!jsIsException(p)) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            if (JS_IsFunction(ctx, then_fn)) {
                let fdata: [1]JSValue = [es_obj];
                const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_es_on_fetch_text, "esTxt", 1, 0, 1, @ptrCast(&fdata)) };
                const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_es_on_fetch_err, "esErr", 1, 0, 1, @ptrCast(&fdata)) };
                let t_args: [2]JSValue = [on_ok, on_err];
                const pr = unsafe { JS_Call(ctx, then_fn, p, 2, @ptrCast(&t_args)) };
                JS_FreeValue(ctx, on_ok);
                JS_FreeValue(ctx, on_err);
                if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
            }
            if (jsIsException(then_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, p);
        } else {
            clearPendingException(ctx);
        }
    } else {
        if (jsIsException(txt_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, txt_fn);
    }
    return jsUndefined();
}

@c fn qjs_es_start_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const es_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(es_obj, g_eventsource_class_id);
    if (ptr == null) return jsUndefined();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    if (d.closed || d.ready_state == 2) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_fetch") };
    if (!JS_IsFunction(ctx, fetch_fn)) {
        if (jsIsException(fetch_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, fetch_fn);
        fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "fetch") };
    }
    defer JS_FreeValue(ctx, fetch_fn);
    if (!JS_IsFunction(ctx, fetch_fn)) {
        esFail(ctx, es_obj, d);
        return jsUndefined();
    }

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    const hdr_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, hdr_obj, "Accept", jsNewString(ctx, "text/event-stream"));
        * = JS_SetPropertyStr(ctx, init_obj, "headers", hdr_obj);
        * = JS_SetPropertyStr(ctx, init_obj, "mode", jsNewString(ctx, "cors"));
        * = JS_SetPropertyStr(ctx, init_obj, "cache", jsNewString(ctx, "no-store"));
        * = JS_SetPropertyStr(ctx, init_obj, "credentials", jsNewString(ctx, if (d.with_credentials) "include" else "same-origin"));
    }

    const send_owner_win = unsafe { JS_GetPropertyStr(ctx, es_obj, "_ownerWindow") };
    defer JS_FreeValue(ctx, send_owner_win);
    const fetch_this = if (send_owner_win.tag == JS_TAG_OBJECT) send_owner_win else global;

    const url_js = newJsStr(ctx, d.url);
    let f_args: [2]JSValue = [url_js, init_obj];
    const promise = unsafe { JS_Call(ctx, fetch_fn, fetch_this, 2, @ptrCast(&f_args)) };
    JS_FreeValue(ctx, url_js);
    if (jsIsException(promise)) {
        clearPendingException(ctx);
        esFail(ctx, es_obj, d);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, promise);

    const then_fn = unsafe { JS_GetPropertyStr(ctx, promise, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let fdata: [1]JSValue = [es_obj];
        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_es_on_fetch_resp, "esResp", 1, 0, 1, @ptrCast(&fdata)) };
        const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_es_on_fetch_err, "esErr", 1, 0, 1, @ptrCast(&fdata)) };
        let t_args: [2]JSValue = [on_ok, on_err];
        const pr = unsafe { JS_Call(ctx, then_fn, promise, 2, @ptrCast(&t_args)) };
        JS_FreeValue(ctx, on_ok);
        JS_FreeValue(ctx, on_err);
        if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
    } else if (jsIsException(then_fn)) {
        clearPendingException(ctx);
    }
    return jsUndefined();
}

@c fn qjs_es_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'EventSource': Please use the 'new' operator.");
    }
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'EventSource': 1 argument required, but only 0 present.");
    }

    let resolved = UrlPartsOut{ href: "", origin: "" };
    if (!resolveUrlParts(ctx, unsafe { argv[0] }, &resolved)) {
        return throwDOMException(ctx, "Failed to construct 'EventSource': The URL is invalid.", "SyntaxError");
    }
    const resolved_href = resolved.href;
    const resolved_origin = resolved.origin;

    let with_creds = false;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        const wc_val = unsafe { JS_GetPropertyStr(ctx, argv[1], "withCredentials") };
        if (!jsIsException(wc_val)) {
            with_creds = jsToBool(ctx, wc_val);
            JS_FreeValue(ctx, wc_val);
        } else {
            clearPendingException(ctx);
        }
    }

    const obj = JS_NewObjectClass(ctx, g_eventsource_class_id);
    if (jsIsException(obj)) {
        freeSlice(resolved_href);
        freeSlice(resolved_origin);
        return obj;
    }

    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(proto) && !jsIsException(proto) && proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    if (jsIsException(proto)) clearPendingException(ctx) else JS_FreeValue(ctx, proto);

    // QuickJS opaque state object released by GC finalizer (`qjs_es_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(EventSourceData) } catch {
        freeSlice(resolved_href);
        freeSlice(resolved_origin);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = EventSourceData{
        url: resolved_href,
        origin: resolved_origin,
        with_credentials: with_creds,
        ready_state: 0,
        closed: false,
        last_event_id: dupSlice(""),
        retry_ms: 50,
        reconnect_count: 0,
        onopen: jsNull(),
        onmessage: jsNull(),
        onerror: jsNull(),
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_timeout = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    defer JS_FreeValue(ctx, set_timeout);
    if (JS_IsFunction(ctx, set_timeout)) {
        let fdata: [1]JSValue = [obj];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_es_start_cb, "esStart", 0, 0, 1, @ptrCast(&fdata)) };
        let args: [2]JSValue = [cb, jsInt(0)];
        const tr = unsafe { JS_Call(ctx, set_timeout, global, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, cb);
        if (jsIsException(tr)) clearPendingException(ctx) else JS_FreeValue(ctx, tr);
    } else if (jsIsException(set_timeout)) {
        clearPendingException(ctx);
    }
    return obj;
}

@c fn qjs_es_get_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.url);
}

@c fn qjs_es_get_with_credentials(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    return jsBool(d.with_credentials);
}

@c fn qjs_es_get_ready_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, d.ready_state));
}

@c fn qjs_es_get_onopen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.onopen);
}

@c fn qjs_es_set_onopen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, d.onopen);
    d.onopen = if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();
    syncEventHandlerSlot(ctx, this_val, "open", d.onopen);
    return jsUndefined();
}

@c fn qjs_es_get_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.onmessage);
}

@c fn qjs_es_set_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, d.onmessage);
    d.onmessage = if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();
    syncEventHandlerSlot(ctx, this_val, "message", d.onmessage);
    return jsUndefined();
}

@c fn qjs_es_get_onerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.onerror);
}

@c fn qjs_es_set_onerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, d.onerror);
    d.onerror = if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();
    syncEventHandlerSlot(ctx, this_val, "error", d.onerror);
    return jsUndefined();
}

@c fn qjs_es_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_eventsource_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*EventSourceData, @ptrCast(ptr.?)) };
    d.closed = true;
    d.ready_state = 2;
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 4. Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerXhrSseClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // Resolve EventTarget.prototype
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, et_proto);

    // 1. XMLHttpRequestEventTarget (inherits EventTarget.prototype)
    if (g_xhr_event_target_class_id == 0) * = JS_NewClassID(rt, &g_xhr_event_target_class_id);
    let xhr_et_def = JSClassDef{
        class_name: "XMLHttpRequestEventTarget",
        finalizer: qjs_xhr_et_finalizer,
        gc_mark: qjs_xhr_et_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_xhr_event_target_class_id, &xhr_et_def);
    webidlRegisterDescriptor(g_xhr_event_target_class_id, 0, "XMLHttpRequestEventTarget");

    const xhr_et_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, xhr_et_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, xhr_et_proto, "onloadstart", qjs_xhr_get_onloadstart, qjs_xhr_set_onloadstart);
    webidlDefineGetterSetter(ctx, xhr_et_proto, "onprogress", qjs_xhr_get_onprogress, qjs_xhr_set_onprogress);
    webidlDefineGetterSetter(ctx, xhr_et_proto, "onabort", qjs_xhr_get_onabort, qjs_xhr_set_onabort);
    webidlDefineGetterSetter(ctx, xhr_et_proto, "onerror", qjs_xhr_get_onerror, qjs_xhr_set_onerror);
    webidlDefineGetterSetter(ctx, xhr_et_proto, "onload", qjs_xhr_get_onload, qjs_xhr_set_onload);
    webidlDefineGetterSetter(ctx, xhr_et_proto, "ontimeout", qjs_xhr_get_ontimeout, qjs_xhr_set_ontimeout);
    webidlDefineGetterSetter(ctx, xhr_et_proto, "onloadend", qjs_xhr_get_onloadend, qjs_xhr_set_onloadend);
    webidlDefineToStringTag(ctx, xhr_et_proto, "XMLHttpRequestEventTarget");
    JS_SetClassProto(ctx, g_xhr_event_target_class_id, JS_DupValue(ctx, xhr_et_proto));

    const xhr_et_ctor = unsafe { JS_NewCFunction2(ctx, qjs_xhr_et_ctor, "XMLHttpRequestEventTarget", 0, JS_CFUNC_constructor, 0) };
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, xhr_et_ctor, et_ctor);
    }
    * = JS_SetConstructor(ctx, xhr_et_ctor, xhr_et_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "XMLHttpRequestEventTarget", xhr_et_ctor, JS_PROP_C_W_E); }

    // 2. XMLHttpRequestUpload (inherits XMLHttpRequestEventTarget.prototype)
    if (g_xhr_upload_class_id == 0) * = JS_NewClassID(rt, &g_xhr_upload_class_id);
    let xhr_up_def = JSClassDef{
        class_name: "XMLHttpRequestUpload",
        finalizer: qjs_xhr_upload_finalizer,
        gc_mark: qjs_xhr_upload_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_xhr_upload_class_id, &xhr_up_def);
    webidlRegisterDescriptor(g_xhr_upload_class_id, g_xhr_event_target_class_id, "XMLHttpRequestUpload");

    const xhr_up_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, xhr_up_proto, xhr_et_proto);
    webidlDefineToStringTag(ctx, xhr_up_proto, "XMLHttpRequestUpload");
    JS_SetClassProto(ctx, g_xhr_upload_class_id, JS_DupValue(ctx, xhr_up_proto));

    const xhr_up_ctor = unsafe { JS_NewCFunction2(ctx, qjs_xhr_upload_ctor, "XMLHttpRequestUpload", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetPrototype(ctx, xhr_up_ctor, xhr_et_ctor);
    * = JS_SetConstructor(ctx, xhr_up_ctor, xhr_up_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "XMLHttpRequestUpload", xhr_up_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, xhr_up_proto);

    // 3. XMLHttpRequest (inherits XMLHttpRequestEventTarget.prototype)
    if (g_xhr_class_id == 0) * = JS_NewClassID(rt, &g_xhr_class_id);
    let xhr_def = JSClassDef{
        class_name: "XMLHttpRequest",
        finalizer: qjs_xhr_finalizer,
        gc_mark: qjs_xhr_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_xhr_class_id, &xhr_def);
    webidlRegisterDescriptor(g_xhr_class_id, g_xhr_event_target_class_id, "XMLHttpRequest");

    const xhr_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, xhr_proto, xhr_et_proto);
    webidlDefineGetterSetter(ctx, xhr_proto, "readyState", qjs_xhr_get_ready_state, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "status", qjs_xhr_get_status, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "statusText", qjs_xhr_get_status_text, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "responseURL", qjs_xhr_get_response_url, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "responseType", qjs_xhr_get_response_type, qjs_xhr_set_response_type);
    webidlDefineGetterSetter(ctx, xhr_proto, "response", qjs_xhr_get_response, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "responseText", qjs_xhr_get_response_text, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "responseXML", qjs_xhr_get_response_xml, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "timeout", qjs_xhr_get_timeout, qjs_xhr_set_timeout);
    webidlDefineGetterSetter(ctx, xhr_proto, "withCredentials", qjs_xhr_get_with_credentials, qjs_xhr_set_with_credentials);
    webidlDefineGetterSetter(ctx, xhr_proto, "upload", qjs_xhr_get_upload, null);
    webidlDefineGetterSetter(ctx, xhr_proto, "onreadystatechange", qjs_xhr_get_onreadystatechange, qjs_xhr_set_onreadystatechange);
    webidlDefineMethod(ctx, xhr_proto, "open", qjs_xhr_open, 2);
    webidlDefineMethod(ctx, xhr_proto, "setRequestHeader", qjs_xhr_set_request_header, 2);
    webidlDefineMethod(ctx, xhr_proto, "getResponseHeader", qjs_xhr_get_response_header, 1);
    webidlDefineMethod(ctx, xhr_proto, "getAllResponseHeaders", qjs_xhr_get_all_response_headers, 0);
    webidlDefineMethod(ctx, xhr_proto, "overrideMimeType", qjs_xhr_override_mime_type, 1);
    webidlDefineMethod(ctx, xhr_proto, "abort", qjs_xhr_abort, 0);
    webidlDefineMethod(ctx, xhr_proto, "send", qjs_xhr_send, 0);
    webidlDefineToStringTag(ctx, xhr_proto, "XMLHttpRequest");
    JS_SetClassProto(ctx, g_xhr_class_id, JS_DupValue(ctx, xhr_proto));

    const xhr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_xhr_ctor, "XMLHttpRequest", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetPrototype(ctx, xhr_ctor, xhr_et_ctor);
    * = JS_SetConstructor(ctx, xhr_ctor, xhr_proto);
    webidlDefineConstant(ctx, xhr_ctor, xhr_proto, "UNSENT", XHR_UNSENT);
    webidlDefineConstant(ctx, xhr_ctor, xhr_proto, "OPENED", XHR_OPENED);
    webidlDefineConstant(ctx, xhr_ctor, xhr_proto, "HEADERS_RECEIVED", XHR_HEADERS_RECEIVED);
    webidlDefineConstant(ctx, xhr_ctor, xhr_proto, "LOADING", XHR_LOADING);
    webidlDefineConstant(ctx, xhr_ctor, xhr_proto, "DONE", XHR_DONE);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "XMLHttpRequest", xhr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, xhr_proto);
    JS_FreeValue(ctx, xhr_et_proto);

    // 4. EventSource (inherits EventTarget.prototype)
    if (g_eventsource_class_id == 0) * = JS_NewClassID(rt, &g_eventsource_class_id);
    let es_def = JSClassDef{
        class_name: "EventSource",
        finalizer: qjs_es_finalizer,
        gc_mark: qjs_es_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_eventsource_class_id, &es_def);
    webidlRegisterDescriptor(g_eventsource_class_id, 0, "EventSource");

    const es_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, es_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, es_proto, "url", qjs_es_get_url, null);
    webidlDefineGetterSetter(ctx, es_proto, "withCredentials", qjs_es_get_with_credentials, null);
    webidlDefineGetterSetter(ctx, es_proto, "readyState", qjs_es_get_ready_state, null);
    webidlDefineGetterSetter(ctx, es_proto, "onopen", qjs_es_get_onopen, qjs_es_set_onopen);
    webidlDefineGetterSetter(ctx, es_proto, "onmessage", qjs_es_get_onmessage, qjs_es_set_onmessage);
    webidlDefineGetterSetter(ctx, es_proto, "onerror", qjs_es_get_onerror, qjs_es_set_onerror);
    webidlDefineMethod(ctx, es_proto, "close", qjs_es_close, 0);
    webidlDefineToStringTag(ctx, es_proto, "EventSource");
    JS_SetClassProto(ctx, g_eventsource_class_id, JS_DupValue(ctx, es_proto));

    const es_ctor = unsafe { JS_NewCFunction2(ctx, qjs_es_ctor, "EventSource", 1, JS_CFUNC_constructor, 0) };
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, es_ctor, et_ctor);
    }
    * = JS_SetConstructor(ctx, es_ctor, es_proto);
    webidlDefineConstant(ctx, es_ctor, es_proto, "CONNECTING", ES_CONNECTING);
    webidlDefineConstant(ctx, es_ctor, es_proto, "OPEN", ES_OPEN);
    webidlDefineConstant(ctx, es_ctor, es_proto, "CLOSED", ES_CLOSED);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "EventSource", es_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, es_proto);
}
