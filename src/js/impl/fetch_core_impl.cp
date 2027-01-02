// src/js/impl/fetch_core_impl.cp
// Native CP implementation for window.fetch core logic (WHATWG Fetch)

import { OwnedBytes, ManagedVec } from "cap:col";
import { getHostMilliTimestamp } from "../../eval/host_clock.cp";
import {
    stripHttpWhitespace,
    isValidHeaderName,
    isValidHeaderValue,
} from "../../net/headers_parser.cp";
import {
    isForbiddenRequestHeader,
    isForbiddenResponseHeader,
    isForbiddenMethod,
} from "../../net/forbidden_headers.cp";
import {
    isSafelistMethod,
    isSafelistRequestHeader,
    isCorsUnsafeRequestHeader,
    isCorsExposedHeaderName,
    needsPreflight,
    checkCorsResponse,
    checkCorsResponseStrict,
    checkCorsPreflight,
    preflightCacheLookup,
    preflightCacheStore,
    clearPreflightCacheEntries,
} from "../../net/cors.cp";
import {
    ReferrerPolicy,
    parseReferrerPolicy,
    determineReferrer,
} from "../../net/referrer_policy.cp";
import {
    isRedirectStatus,
    originOfUrl,
    isCrossOrigin,
    isProtocolDowngrade,
    computeNextMethod,
    shouldDiscardRequestBody,
    shouldStripReferrerOnRedirect,
    shouldStripAuthorizationOnRedirect,
    isBodyRelatedHeader,
    checkRedirectLoop,
} from "../../net/redirect_walk.cp";
import {
    headersGetClassId,
} from "./fetch_impl.cp";
import {
    requestGetClassId,
    responseGetClassId,
    rrRequestHasBodyStream,
} from "./request_response_impl.cp";
import { perfMonotonicNs, recordResourceTiming, recordResourceTimingTao, recordResourceTimingForWindow, recordResourceTimingForWindowFull, recordResourceTimingForWindowWithContentType, recordResourceTimingForWindowWithContentTypeAndSwCrossOrigin } from "./performance_impl.cp";
import { privateNetworkRefusal } from "../../net/private_network.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JSPropertyEnum,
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
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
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
    webidlCheckBrand,
    webidlDefineMethod,
    webidlExtractBytes,
} from "../webidl_runtime.cp";
import { rrRequestGetBodyBytes } from "./request_response_impl.cp";

@c {
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
    fn JS_AtomToCStringLen(ctx: *const JSContext, plen: *usize, atom: u32): [*]const u8!?;
    fn JS_GetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): JSValue;
    fn JS_Eval(ctx: *const JSContext, input: [*]const u8, input_len: usize, filename: [*]const u8, eval_flags: i32): JSValue;
}

const JS_GPN_STRING_MASK: i32 = 1;
const JS_GPN_ENUM_ONLY: i32 = 16;
const MAX_REDIRECT_COUNT: usize = 20;

let g_empty_u8: [0]u8 = [];
let g_fetch_state_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// GC-Tracked Async State for Fetch Continuations
// ---------------------------------------------------------------------------

pub struct FetchHeaderEntry {
    name: []u8,
    value: []u8,
}

pub struct FetchAsyncState {
    req_obj: JSValue,
    resolve_fn: JSValue,
    reject_fn: JSValue,
    extra_val: JSValue,
    url: []u8,
    method: []u8,
    mode: []u8,
    credentials: []u8,
    redirect_mode: []u8,
    referrer_policy: []u8,
    referrer: []u8,
    doc_origin: []u8,
    doc_url: []u8,
    cache_mode: []u8,
    body_bytes: []u8,
    mime_type: []u8,
    response_content_type: []u8,
    headers_list: ManagedVec<FetchHeaderEntry>,
    visited_urls: ManagedVec<[]u8>,
    redirect_count: usize,
    range_header: []u8,
    has_range: bool,
    redirected: bool,
    is_cross: bool,
    is_navigation: bool,
    is_reload_navigation: bool,
    is_history_navigation: bool,
    initiator_type: []u8,
    initiator_url: JSValue,
    settled: bool,
    from_cache: bool,
    tao_allowed: bool,
    body_size: usize,
    is_sw_response: bool,
    sw_cross_origin: bool,
    start_mono_ns: u64,
    sw_wid: i32,
    sw_stream_id: i32,
    sw_stream_wid: i32,
    sw_host_ctx: (*JSContext)?,
    sw_ctrl_win: JSValue,
    sw_url: []u8,
    on_network_upload: JSValue,
    upload_notified: bool,
    allow_url_credentials: bool,
    needed_preflight: bool,
}

@c fn qjs_fetch_state_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_fetch_state_class_id);
    if (ptr == null) return;
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    JS_FreeValueRT(rt, st.req_obj);
    JS_FreeValueRT(rt, st.resolve_fn);
    JS_FreeValueRT(rt, st.reject_fn);
    JS_FreeValueRT(rt, st.extra_val);
    JS_FreeValueRT(rt, st.sw_ctrl_win);
    JS_FreeValueRT(rt, st.on_network_upload);
    JS_FreeValueRT(rt, st.initiator_url);
    const alloc = std.heap.c_allocator;
    // QuickJS opaque FetchAsyncState owned slices freed by GC finalizer
    unsafe {
        if (st.url.len > 0) alloc.free(st.url);
        if (st.sw_url.len > 0) alloc.free(st.sw_url);
        if (st.method.len > 0) alloc.free(st.method);
        if (st.mode.len > 0) alloc.free(st.mode);
        if (st.credentials.len > 0) alloc.free(st.credentials);
        if (st.redirect_mode.len > 0) alloc.free(st.redirect_mode);
        if (st.referrer_policy.len > 0) alloc.free(st.referrer_policy);
        if (st.referrer.len > 0) alloc.free(st.referrer);
        if (st.doc_origin.len > 0) alloc.free(st.doc_origin);
        if (st.doc_url.len > 0) alloc.free(st.doc_url);
        if (st.cache_mode.len > 0) alloc.free(st.cache_mode);
        if (st.body_bytes.len > 0) alloc.free(st.body_bytes);
        if (st.mime_type.len > 0) alloc.free(st.mime_type);
        if (st.response_content_type.len > 0) alloc.free(st.response_content_type);
        if (st.initiator_type.len > 0) alloc.free(st.initiator_type);
    }
    fcFreeHeaderEntries(alloc, &st.headers_list);
    for (vu of st.visited_urls.items) {
        if (vu.len > 0) unsafe { alloc.free(vu); }
    }
    st.visited_urls.deinit();
    if (st.range_header.len > 0) unsafe { alloc.free(st.range_header); }
    unsafe { alloc.destroy(st); }
}

@c fn qjs_fetch_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    const ptr = JS_GetOpaque(val, g_fetch_state_class_id);
    if (ptr == null) return;
    const st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    JS_MarkValue(rt, st.req_obj, mark_func);
    JS_MarkValue(rt, st.resolve_fn, mark_func);
    JS_MarkValue(rt, st.reject_fn, mark_func);
    JS_MarkValue(rt, st.extra_val, mark_func);
    JS_MarkValue(rt, st.sw_ctrl_win, mark_func);
    JS_MarkValue(rt, st.on_network_upload, mark_func);
    JS_MarkValue(rt, st.initiator_url, mark_func);
}

fn fcIsNonEmptyString(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    JS_FreeCString(ctx, ptr);
    return len > 0;
}

fn fcCaptureInitiatorUrl(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const cur = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_current_initiator_url") };
    if (jsIsException(cur)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (fcIsNonEmptyString(ctx, cur)) return cur;
        JS_FreeValue(ctx, cur);
    }
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (jsIsException(doc)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag == JS_TAG_OBJECT && !jsIsNull(doc)) {
        const cur_script = unsafe { JS_GetPropertyStr(ctx, doc, "_currentScript") };
        if (jsIsException(cur_script)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, cur_script);
        if (cur_script.tag == JS_TAG_OBJECT && !jsIsNull(cur_script)) {
            const src = unsafe { JS_GetPropertyStr(ctx, cur_script, "src") };
            if (jsIsException(src)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                return jsUndefined();
            }
            if (fcIsNonEmptyString(ctx, src)) return src;
            JS_FreeValue(ctx, src);
        }
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Memory, String & Promise Helpers
// ---------------------------------------------------------------------------

fn fcAllocCopy(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) return g_empty_u8[0..0];
    // Owned slice stored in FetchAsyncState / FetchHeaderEntry, freed via fcFreeSlice or GC finalizer
    const out = unsafe { alloc.alloc(u8, s.len) } catch return g_empty_u8[0..0];
    @memcpy(out, s);
    return out;
}

fn fcFreeSlice(alloc: std.mem.Allocator, s: []u8) {
    if (s.len > 0) unsafe { alloc.free(s); }
}

fn fcToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) return g_empty_u8[0..0];
    let out = unsafe { alloc.alloc(u8, s.len) } catch return g_empty_u8[0..0];
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = std.ascii.toLower(s[i]);
    }
    return out;
}

fn fcToUpperAlloc(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) return g_empty_u8[0..0];
    let out = unsafe { alloc.alloc(u8, s.len) } catch return g_empty_u8[0..0];
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = std.ascii.toUpper(s[i]);
    }
    return out;
}

fn fcJsStrDup(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): []u8 {
    let len: usize = 0;
    const ptr_opt = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr_opt == null) return g_empty_u8[0..0];
    const slice = unsafe { ptr_opt.?[0..len] };
    const out = fcAllocCopy(alloc, slice);
    JS_FreeCString(ctx, ptr_opt);
    return out;
}

fn fcGetPropStrDup(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, alloc: std.mem.Allocator): []u8 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) return g_empty_u8[0..0];
    return fcJsStrDup(ctx, v, alloc);
}

fn fcMakeTypeErrorVal(ctx: *JSContext, msg: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "TypeError") };
    defer JS_FreeValue(ctx, ctor);
    const msg_val = jsNewString(ctx, msg);
    let args: [1]JSValue = [msg_val];
    const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, msg_val);
    return err_obj;
}

fn fcMakeAbortReason(ctx: *JSContext, signal: JSValue): JSValue {
    const reason = unsafe { JS_GetPropertyStr(ctx, signal, "reason") };
    if (!jsIsUndefined(reason) && !jsIsException(reason)) return reason;
    JS_FreeValue(ctx, reason);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        const m = jsNewString(ctx, "This operation was aborted");
        const n = jsNewString(ctx, "AbortError");
        let args: [2]JSValue = [m, n];
        const dom_err = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, m);
        JS_FreeValue(ctx, n);
        return dom_err;
    }
    return fcMakeTypeErrorVal(ctx, "This operation was aborted");
}

fn fcIsSignalAborted(ctx: *JSContext, signal: JSValue): bool {
    if (signal.tag != JS_TAG_OBJECT) return false;
    const ab = unsafe { JS_GetPropertyStr(ctx, signal, "aborted") };
    const res = jsToBool(ctx, ab);
    JS_FreeValue(ctx, ab);
    return res;
}

fn fcMakeResolvedPromise(ctx: *JSContext, val: JSValue): JSValue {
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

fn fcMakeRejectedPromise(ctx: *JSContext, err_val: JSValue): JSValue {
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

fn fcRejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    return fcMakeRejectedPromise(ctx, fcMakeTypeErrorVal(ctx, msg));
}

fn fcChainThen(ctx: *JSContext, promise: JSValue, on_fulfill: JSValue, on_reject: JSValue): JSValue {
    const then_fn = unsafe { JS_GetPropertyStr(ctx, promise, "then") };
    if (!JS_IsFunction(ctx, then_fn)) {
        JS_FreeValue(ctx, then_fn);
        JS_FreeValue(ctx, promise);
        JS_FreeValue(ctx, on_fulfill);
        JS_FreeValue(ctx, on_reject);
        return fcRejectTypeError(ctx, "Failed to fetch: invalid promise");
    }
    let args: [2]JSValue = [on_fulfill, on_reject];
    const next_p = JS_Call(ctx, then_fn, promise, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, then_fn);
    JS_FreeValue(ctx, promise);
    JS_FreeValue(ctx, on_fulfill);
    JS_FreeValue(ctx, on_reject);
    return next_p;
}

// ---------------------------------------------------------------------------
// URL & Header Helpers
// ---------------------------------------------------------------------------

fn fcStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn fcStripFragment(url: []const u8): []const u8 {
    if (idx := std.mem.indexOfScalar(u8, url, '#')) {
        return url[0..idx];
    }
    return url;
}

fn fcHasCredentialsInUrl(url: []const u8): bool {
    const scheme_end = std.mem.indexOf(u8, url, "://") ?? return false;
    const after_scheme = url[scheme_end + 3..];
    let slash_idx = after_scheme.len;
    if (si := std.mem.indexOfScalar(u8, after_scheme, '/')) slash_idx = si;
    if (qi := std.mem.indexOfScalar(u8, after_scheme[0..slash_idx], '?')) slash_idx = qi;
    if (fi := std.mem.indexOfScalar(u8, after_scheme[0..slash_idx], '#')) slash_idx = fi;
    const authority = after_scheme[0..slash_idx];
    const at_idx = std.mem.lastIndexOfScalar(u8, authority, '@') ?? return false;
    const userinfo = authority[0..at_idx];
    if (userinfo.len == 0 || std.mem.eql(u8, userinfo, ":")) return false;
    return true;
}

fn fcResolveUrl(ctx: *JSContext, raw_url: []const u8, base_url: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) {
        return fcAllocCopy(alloc, raw_url);
    }
    const u_val = jsNewString(ctx, raw_url);
    const b_val = jsNewString(ctx, base_url);
    let args: [2]JSValue = [u_val, b_val];
    const argc_n: i32 = if (base_url.len > 0) 2 else 1;
    const url_obj = unsafe { JS_CallConstructor(ctx, url_ctor, argc_n, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, u_val);
    JS_FreeValue(ctx, b_val);
    if (jsIsException(url_obj)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return null;
    }
    const href = fcGetPropStrDup(ctx, url_obj, "href", alloc);
    JS_FreeValue(ctx, url_obj);
    return href;
}

fn fcGetWindowLocation(ctx: *JSContext, this_val: JSValue, alloc: std.mem.Allocator): { href: []u8, origin: []u8 } {
    let href: []u8 = g_empty_u8[0..0];
    let origin: []u8 = g_empty_u8[0..0];

    let loc_obj = jsUndefined();
    if (this_val.tag == JS_TAG_OBJECT) {
        loc_obj = unsafe { JS_GetPropertyStr(ctx, this_val, "location") };
    }
    if (jsIsUndefined(loc_obj) || jsIsNull(loc_obj) || jsIsException(loc_obj)) {
        JS_FreeValue(ctx, loc_obj);
        const global = JS_GetGlobalObject(ctx);
        loc_obj = unsafe { JS_GetPropertyStr(ctx, global, "location") };
        JS_FreeValue(ctx, global);
    }
    if (loc_obj.tag == JS_TAG_OBJECT) {
        href = fcGetPropStrDup(ctx, loc_obj, "href", alloc);
        origin = fcGetPropStrDup(ctx, loc_obj, "origin", alloc);
    }
    JS_FreeValue(ctx, loc_obj);

    if (origin.len == 0 || std.mem.eql(u8, origin, "about:") || std.mem.eql(u8, href, "about:blank")) {
        fcFreeSlice(alloc, origin);
        origin = fcAllocCopy(alloc, "null");
    }
    return { href: href, origin: origin };
}

fn fcFreeHeaderEntries(alloc: std.mem.Allocator, list: *ManagedVec<FetchHeaderEntry>) {
    for (entry of list.items) {
        fcFreeSlice(alloc, entry.name);
        fcFreeSlice(alloc, entry.value);
    }
    list.deinit();
}

fn fcSetOrUpdateHeader(alloc: std.mem.Allocator, list: *ManagedVec<FetchHeaderEntry>, name: []const u8, value: []const u8) {
    const low_name = fcToLowerAlloc(alloc, name);
    for (*entry of list.items) {
        if (std.mem.eql(u8, entry.name, low_name)) {
            fcFreeSlice(alloc, low_name);
            fcFreeSlice(alloc, entry.value);
            entry.value = fcAllocCopy(alloc, value);
            return;
        }
    }
    const v_copy = fcAllocCopy(alloc, value);
    list.push(FetchHeaderEntry{ name: low_name, value: v_copy }) catch {
        fcFreeSlice(alloc, low_name);
        fcFreeSlice(alloc, v_copy);
    };
}

fn fcAppendHeader(alloc: std.mem.Allocator, list: *ManagedVec<FetchHeaderEntry>, name: []const u8, value: []const u8) {
    const low_name = fcToLowerAlloc(alloc, name);
    for (*entry of list.items) {
        if (std.mem.eql(u8, entry.name, low_name)) {
            fcFreeSlice(alloc, low_name);
            let combined_ob = OwnedBytes.init(alloc);
            combined_ob.appendSlice(entry.value) catch return;
            combined_ob.appendSlice(", ") catch return;
            combined_ob.appendSlice(value) catch return;
            const combined = combined_ob.toOwnedSlice() catch return;
            fcFreeSlice(alloc, entry.value);
            entry.value = combined;
            return;
        }
    }
    const v_copy = fcAllocCopy(alloc, value);
    list.push(FetchHeaderEntry{ name: low_name, value: v_copy }) catch {
        fcFreeSlice(alloc, low_name);
        fcFreeSlice(alloc, v_copy);
    };
}

fn fcFindHeader(list: []const FetchHeaderEntry, name_lower: []const u8): ([]const u8)? {
    for (entry of list) {
        if (std.mem.eql(u8, entry.name, name_lower)) return entry.value;
    }
    return null;
}

fn fcRemoveHeader(alloc: std.mem.Allocator, list: *ManagedVec<FetchHeaderEntry>, name_lower: []const u8) {
    let i: usize = 0;
    while (i < list.items.len) {
        if (std.mem.eql(u8, list.items[i].name, name_lower)) {
            fcFreeSlice(alloc, list.items[i].name);
            fcFreeSlice(alloc, list.items[i].value);
            * = list.orderedRemove(i);
        } else {
            i += 1;
        }
    }
}

fn fcExtractHeadersFromJS(ctx: *JSContext, hdrs_val: JSValue, alloc: std.mem.Allocator, list: *ManagedVec<FetchHeaderEntry>) {
    if (hdrs_val.tag != JS_TAG_OBJECT) return;
    const entries_fn = unsafe { JS_GetPropertyStr(ctx, hdrs_val, "entries") };
    if (JS_IsFunction(ctx, entries_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const iter = JS_Call(ctx, entries_fn, hdrs_val, 0, unsafe { @ptrCast(&dummy[0]) });
        JS_FreeValue(ctx, entries_fn);
        if (iter.tag == JS_TAG_OBJECT) {
            const next_fn = unsafe { JS_GetPropertyStr(ctx, iter, "next") };
            if (JS_IsFunction(ctx, next_fn)) {
                while (true) {
                    let step_dummy: [1]JSValue = [jsUndefined()];
                    const step = JS_Call(ctx, next_fn, iter, 0, unsafe { @ptrCast(&step_dummy[0]) });
                    if (jsIsException(step) || step.tag != JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, step);
                        break;
                    }
                    const done_val = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                    const is_done = jsToBool(ctx, done_val);
                    JS_FreeValue(ctx, done_val);
                    if (is_done) {
                        JS_FreeValue(ctx, step);
                        break;
                    }
                    const pair = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                    JS_FreeValue(ctx, step);
                    if (JS_IsArray(pair)) {
                        const k_val = JS_GetPropertyUint32(ctx, pair, 0);
                        const v_val = JS_GetPropertyUint32(ctx, pair, 1);
                        const k_str = fcJsStrDup(ctx, k_val, alloc);
                        const v_str = fcJsStrDup(ctx, v_val, alloc);
                        JS_FreeValue(ctx, k_val);
                        JS_FreeValue(ctx, v_val);
                        if (k_str.len > 0) {
                            fcAppendHeader(alloc, list, k_str, v_str);
                        }
                        fcFreeSlice(alloc, k_str);
                        fcFreeSlice(alloc, v_str);
                    }
                    JS_FreeValue(ctx, pair);
                }
            }
            JS_FreeValue(ctx, next_fn);
        }
        JS_FreeValue(ctx, iter);
        return;
    }
    JS_FreeValue(ctx, entries_fn);

    // Fallback: plain JS object keys
    let ptab: [*]JSPropertyEnum!? = null;
    let plen: u32 = 0;
    if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, hdrs_val, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) == 0) {
        if (ptab != null) {
            let idx: u32 = 0;
            while (idx < plen) : (idx += 1) {
                const atom = unsafe { ptab.?[idx].atom };
                let klen: usize = 0;
                const kptr = JS_AtomToCStringLen(ctx, &klen, atom);
                if (kptr != null) {
                    const k_slice = unsafe { kptr.?[0..klen] };
                    const v_val = JS_GetProperty(ctx, hdrs_val, atom);
                    if (!jsIsUndefined(v_val) && !jsIsNull(v_val)) {
                        const v_str = fcJsStrDup(ctx, v_val, alloc);
                        fcSetOrUpdateHeader(alloc, list, k_slice, v_str);
                        fcFreeSlice(alloc, v_str);
                    }
                    JS_FreeValue(ctx, v_val);
                    JS_FreeCString(ctx, kptr);
                }
            }
            JS_FreePropertyEnum(ctx, ptab, plen);
        }
    }
}

fn fcHeadersListToJSObject(ctx: *JSContext, list: []const FetchHeaderEntry): JSValue {
    const obj = JS_NewObject(ctx);
    for (entry of list) {
        if (entry.name.len == 0 || (entry.name[0] == '_' && !std.ascii.eqlIgnoreCase(entry.name, "__capsurf_no_redirect") && !std.ascii.eqlIgnoreCase(entry.name, "__capsurf_credentials"))) continue;
        let c_key = OwnedBytes.init(std.heap.c_allocator);
        c_key.appendSlice(entry.name) catch continue;
        c_key.appendByte(0) catch continue;
        const v_js = jsNewString(ctx, entry.value);
        * = unsafe { JS_SetPropertyStr(ctx, obj, @ptrCast(c_key.asSlice().ptr), v_js) };
    }
    return obj;
}

fn fcBuildFilteredResponseHeadersObj(
    ctx: *JSContext,
    list: []const FetchHeaderEntry,
    res_type: []const u8,
    credentials_include: bool,
): JSValue {
    const obj = JS_NewObject(ctx);
    const is_cors = std.mem.eql(u8, res_type, "cors");
    const expose_val = if (is_cors) (fcFindHeader(list, "access-control-expose-headers") ?? "") else "";
    for (entry of list) {
        if (entry.name.len == 0 || (entry.name[0] == '_' && !std.ascii.eqlIgnoreCase(entry.name, "__capsurf_no_redirect"))) continue;
        if (isForbiddenResponseHeader(entry.name)) continue;
        if (is_cors && !isCorsExposedHeaderName(expose_val, entry.name, credentials_include)) continue;
        let c_key = OwnedBytes.init(std.heap.c_allocator);
        c_key.appendSlice(entry.name) catch continue;
        c_key.appendByte(0) catch continue;
        const v_js = jsNewString(ctx, entry.value);
        * = unsafe { JS_SetPropertyStr(ctx, obj, @ptrCast(c_key.asSlice().ptr), v_js) };
    }
    return obj;
}

// ---------------------------------------------------------------------------
// Response Construction Helper
// ---------------------------------------------------------------------------

fn fcMakeFetchedResponse(
    ctx: *JSContext,
    body_val: JSValue,
    status: i32,
    status_text: []const u8,
    url: []const u8,
    res_type: []const u8,
    redirected: bool,
    headers_js: JSValue,
): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const resp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Response") };
    defer JS_FreeValue(ctx, resp_ctor);

    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "status", jsIntVal(status)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "statusText", jsNewString(ctx, status_text)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "url", jsNewString(ctx, url)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "type", jsNewString(ctx, res_type)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "redirected", jsBool(redirected)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "_immutableHeaders", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "_allowAnyStatus", jsBool(true)) };
    if (!jsIsUndefined(headers_js) && !jsIsNull(headers_js)) {
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "headers", JS_DupValue(ctx, headers_js)) };
    }

    if (JS_IsFunction(ctx, resp_ctor)) {
        let args: [2]JSValue = [body_val, init_obj];
        const resp = unsafe { JS_CallConstructor(ctx, resp_ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, init_obj);
        if (!jsIsException(resp)) {
            return resp;
        }
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, init_obj);
    }
    return jsUndefined();
}

fn jsIntVal(n: i32): JSValue {
    return jsInt(n);
}

// ---------------------------------------------------------------------------
// data: URL Processor (WHATWG Fetch)
// ---------------------------------------------------------------------------

fn fcIsHttpTokenChar(c: u8): bool {
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return true;
    return switch (c) {
        '!', '#', '$', '%', '&', '\'', '*', '+', '-', '.', '^', '_', '`', '|', '~' => true,
        else => false,
    };
}

fn fcIsHttpTokenStr(s: []const u8): bool {
    if (s.len == 0) return false;
    for (c of s) {
        if (!fcIsHttpTokenChar(c)) return false;
    }
    return true;
}

fn fcNormalizeDataMime(alloc: std.mem.Allocator, raw_mime: []const u8): []u8 {
    const trimmed = stripHttpWhitespace(raw_mime);
    if (trimmed.len == 0) return fcAllocCopy(alloc, "text/plain;charset=US-ASCII");
    const slash_idx = std.mem.indexOfScalar(u8, trimmed, '/') ?? return fcAllocCopy(alloc, "text/plain;charset=US-ASCII");
    if (slash_idx == 0) return fcAllocCopy(alloc, "text/plain;charset=US-ASCII");
    const type_part = trimmed[0..slash_idx];
    if (!fcIsHttpTokenStr(type_part)) return fcAllocCopy(alloc, "text/plain;charset=US-ASCII");

    const after_slash = trimmed[slash_idx + 1..];
    const semi_idx_opt = std.mem.indexOfScalar(u8, after_slash, ';');
    const sub_raw = if (semi_idx_opt != null) after_slash[0..semi_idx_opt.?] else after_slash;
    const sub_part = std.mem.trimEnd(u8, sub_raw, " \t\r\n");
    if (!fcIsHttpTokenStr(sub_part)) return fcAllocCopy(alloc, "text/plain;charset=US-ASCII");

    let out = OwnedBytes.init(alloc);
    const low_type = fcToLowerAlloc(alloc, type_part);
    const low_sub = fcToLowerAlloc(alloc, sub_part);
    out.appendSlice(low_type) catch {};
    out.appendByte('/') catch {};
    out.appendSlice(low_sub) catch {};
    fcFreeSlice(alloc, low_type);
    fcFreeSlice(alloc, low_sub);

    if (semi_idx_opt != null) {
        const rest_params = stripHttpWhitespace(after_slash[semi_idx_opt.? + 1..]);
        if (rest_params.len > 0) {
            out.appendByte(';') catch {};
            out.appendSlice(rest_params) catch {};
        }
    }
    if (s := out.toOwnedSlice() catch null) return s;
    return fcAllocCopy(alloc, "text/plain;charset=US-ASCII");
}

fn fcHexVal(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return null;
}

fn fcPercentDecodeAlloc(alloc: std.mem.Allocator, input: []const u8): []u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < input.len) {
        if (input[i] == '%' && i + 2 < input.len) {
            const hi = fcHexVal(input[i + 1]);
            const lo = fcHexVal(input[i + 2]);
            if (hi != null && lo != null) {
                out.appendByte((hi.? << 4) | lo.?) catch {};
                i += 3;
                continue;
            }
        }
        out.appendByte(input[i]) catch {};
        i += 1;
    }
    if (s := out.toOwnedSlice() catch null) return s;
    return g_empty_u8[0..0];
}

fn fcHandleDataUrl(ctx: *JSContext, url_str: []const u8, method: []const u8, redirected: bool): JSValue {
    const alloc = std.heap.c_allocator;
    const no_frag = fcStripFragment(url_str);
    if (no_frag.len < 5) {
        return fcRejectTypeError(ctx, "Failed to fetch: invalid data URL");
    }
    const data_raw = no_frag[5..];
    const comma_idx = std.mem.indexOfScalar(u8, data_raw, ',') ?? {
        return fcRejectTypeError(ctx, "Failed to fetch: invalid data URL");
    };
    const meta_raw = stripHttpWhitespace(data_raw[0..comma_idx]);
    const payload_raw = data_raw[comma_idx + 1..];

    let is_base64 = false;
    let mime_raw = meta_raw;
    if (meta_raw.len >= 7 && fcStartsWithIgnoreCase(meta_raw[meta_raw.len - 7..], ";base64")) {
        is_base64 = true;
        mime_raw = stripHttpWhitespace(meta_raw[0..meta_raw.len - 7]);
    }

    let mime_owned: []u8 = g_empty_u8[0..0];
    if (mime_raw.len == 0) {
        mime_owned = fcAllocCopy(alloc, "text/plain;charset=US-ASCII");
    } else if (mime_raw[0] == ';') {
        let prefixed = OwnedBytes.init(alloc);
        prefixed.appendSlice("text/plain") catch return fcRejectTypeError(ctx, "Out of memory");
        prefixed.appendSlice(mime_raw) catch return fcRejectTypeError(ctx, "Out of memory");
        mime_owned = fcNormalizeDataMime(alloc, prefixed.asSlice());
    } else {
        mime_owned = fcNormalizeDataMime(alloc, mime_raw);
    }
    defer fcFreeSlice(alloc, mime_owned);

    let body_js = jsNull();
    if (!std.mem.eql(u8, method, "HEAD")) {
        const pct_decoded = fcPercentDecodeAlloc(alloc, payload_raw);
        defer fcFreeSlice(alloc, pct_decoded);

        if (is_base64) {
            let clean_b64 = OwnedBytes.init(alloc);
            for (c of pct_decoded) {
                if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C) {
                    clean_b64.appendByte(c) catch {};
                }
            }
            const b64_slice = clean_b64.asSlice();
            const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_slice) catch {
                return fcRejectTypeError(ctx, "Failed to fetch: invalid base64 in data URL");
            };
            let dec_buf = OwnedBytes.init(alloc);
            dec_buf.reserve(dec_len) catch return fcRejectTypeError(ctx, "Out of memory");
            dec_buf.len = dec_len;
            dec_buf.items = dec_buf.buf[0..dec_len];
            std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_slice) catch {
                return fcRejectTypeError(ctx, "Failed to fetch: invalid base64 in data URL");
            };
            body_js = JS_NewUint8ArrayCopy(ctx, dec_buf.asSlice().ptr, dec_len);
        } else {
            body_js = JS_NewUint8ArrayCopy(ctx, pct_decoded.ptr, pct_decoded.len);
        }
    }

    const hdrs_js = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, hdrs_js, "content-type", jsNewString(ctx, mime_owned)) };
    const resp = fcMakeFetchedResponse(ctx, body_js, 200, "OK", no_frag, "basic", redirected, hdrs_js);
    JS_FreeValue(ctx, body_js);
    JS_FreeValue(ctx, hdrs_js);
    return fcMakeResolvedPromise(ctx, resp);
}

// ---------------------------------------------------------------------------
// blob: URL Processor
// ---------------------------------------------------------------------------

fn fcParseRangeHeader(raw: []const u8, total_len: usize): { ok: bool, start: usize, end: usize } {
    const trimmed = stripHttpWhitespace(raw);
    if (!fcStartsWithIgnoreCase(trimmed, "bytes=")) return { ok: false, start: 0, end: 0 };
    const spec = stripHttpWhitespace(trimmed[6..]);
    const dash_idx = std.mem.indexOfScalar(u8, spec, '-') ?? return { ok: false, start: 0, end: 0 };
    const start_s = stripHttpWhitespace(spec[0..dash_idx]);
    const end_s = stripHttpWhitespace(spec[dash_idx + 1..]);
    if (start_s.len == 0 && end_s.len == 0) return { ok: false, start: 0, end: 0 };
    if (total_len == 0) return { ok: false, start: 0, end: 0 };

    if (start_s.len == 0) {
        const suffix = std.fmt.parseInt(usize, end_s, 10) catch return { ok: false, start: 0, end: 0 };
        if (suffix == 0) return { ok: false, start: 0, end: 0 };
        const s_idx = if (suffix >= total_len) 0 else total_len - suffix;
        return { ok: true, start: s_idx, end: total_len - 1 };
    }
    const s_idx = std.fmt.parseInt(usize, start_s, 10) catch return { ok: false, start: 0, end: 0 };
    let e_idx = total_len - 1;
    if (end_s.len > 0) {
        const parsed_e = std.fmt.parseInt(usize, end_s, 10) catch return { ok: false, start: 0, end: 0 };
        if (parsed_e < e_idx) e_idx = parsed_e;
    }
    if (s_idx >= total_len || s_idx > e_idx) return { ok: false, start: 0, end: 0 };
    return { ok: true, start: s_idx, end: e_idx };
}

@c fn qjs_blob_ab_then_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return fcRejectTypeError(ctx, "Failed to fetch blob URL");
    const ab_val = unsafe { argv[0] };
    const url_val = unsafe { func_data[0] };
    const mime_val = unsafe { func_data[1] };
    const has_range_val = unsafe { func_data[2] };
    const range_val = unsafe { func_data[3] };

    const alloc = std.heap.c_allocator;
    const url_s = fcJsStrDup(ctx, url_val, alloc);
    defer fcFreeSlice(alloc, url_s);
    const mime_s = fcJsStrDup(ctx, mime_val, alloc);
    defer fcFreeSlice(alloc, mime_s);

    const bytes = webidlExtractBytes(ctx, ab_val, alloc) ?? g_empty_u8[0..0];
    defer fcFreeSlice(alloc, bytes);

    const has_range = jsToBool(ctx, has_range_val);
    if (has_range) {
        const range_s = fcJsStrDup(ctx, range_val, alloc);
        defer fcFreeSlice(alloc, range_s);
        const parsed = fcParseRangeHeader(range_s, bytes.len);
        if (!parsed.ok) {
            return fcRejectTypeError(ctx, "Failed to fetch blob URL: Range not satisfiable");
        }
        const slice = bytes[parsed.start..parsed.end + 1];
        const body_u8 = JS_NewUint8ArrayCopy(ctx, slice.ptr, slice.len);
        const hdrs_js = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, hdrs_js, "content-type", jsNewString(ctx, mime_s)) };
        let len_buf: [32]u8 = undefined;
        const len_str = std.fmt.bufPrint(&len_buf, "{d}", .{ slice.len }) catch "0";
        * = unsafe { JS_SetPropertyStr(ctx, hdrs_js, "content-length", jsNewString(ctx, len_str)) };
        let cr_buf: [96]u8 = undefined;
        const cr_str = std.fmt.bufPrint(&cr_buf, "bytes {d}-{d}/{d}", .{ parsed.start, parsed.end, bytes.len }) catch "";
        * = unsafe { JS_SetPropertyStr(ctx, hdrs_js, "content-range", jsNewString(ctx, cr_str)) };
        const resp = fcMakeFetchedResponse(ctx, body_u8, 206, "Partial Content", url_s, "basic", false, hdrs_js);
        JS_FreeValue(ctx, body_u8);
        JS_FreeValue(ctx, hdrs_js);
        return resp;
    }

    const body_u8 = JS_NewUint8ArrayCopy(ctx, bytes.ptr, bytes.len);
    const hdrs_js = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, hdrs_js, "content-type", jsNewString(ctx, mime_s)) };
    let len_buf: [32]u8 = undefined;
    const len_str = std.fmt.bufPrint(&len_buf, "{d}", .{ bytes.len }) catch "0";
    * = unsafe { JS_SetPropertyStr(ctx, hdrs_js, "content-length", jsNewString(ctx, len_str)) };
    const resp = fcMakeFetchedResponse(ctx, body_u8, 200, "OK", url_s, "basic", false, hdrs_js);
    JS_FreeValue(ctx, body_u8);
    JS_FreeValue(ctx, hdrs_js);
    return resp;
}

fn fcHandleBlobUrl(
    ctx: *JSContext,
    req_obj: JSValue,
    url_str: []const u8,
    method: []const u8,
    req_headers: []const FetchHeaderEntry,
): JSValue {
    if (!std.mem.eql(u8, method, "GET")) {
        return fcRejectTypeError(ctx, "Failed to fetch blob URL: method must be GET");
    }
    const blob_key = fcStripFragment(url_str);
    let blob_obj = unsafe { JS_GetPropertyStr(ctx, req_obj, "_blobObj") };
    if (blob_obj.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, blob_obj);
        const global = JS_GetGlobalObject(ctx);
        const reg = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_blob_registry") };
        JS_FreeValue(ctx, global);
        if (reg.tag == JS_TAG_OBJECT) {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, reg, "get") };
            if (JS_IsFunction(ctx, get_fn)) {
                const k_val = jsNewString(ctx, blob_key);
                let args: [1]JSValue = [k_val];
                blob_obj = JS_Call(ctx, get_fn, reg, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, k_val);
            } else {
                blob_obj = jsUndefined();
            }
            JS_FreeValue(ctx, get_fn);
        } else {
            blob_obj = jsUndefined();
        }
        JS_FreeValue(ctx, reg);
    }
    if (blob_obj.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, blob_obj);
        return fcRejectTypeError(ctx, "Failed to fetch blob URL");
    }

    const alloc = std.heap.c_allocator;
    const blob_mime = fcGetPropStrDup(ctx, blob_obj, "type", alloc);
    defer fcFreeSlice(alloc, blob_mime);
    const ab_fn = unsafe { JS_GetPropertyStr(ctx, blob_obj, "arrayBuffer") };
    if (!JS_IsFunction(ctx, ab_fn)) {
        JS_FreeValue(ctx, ab_fn);
        JS_FreeValue(ctx, blob_obj);
        return fcRejectTypeError(ctx, "Failed to fetch blob URL: invalid Blob");
    }
    let dummy: [1]JSValue = [jsUndefined()];
    const p_buf = JS_Call(ctx, ab_fn, blob_obj, 0, unsafe { @ptrCast(&dummy[0]) });
    JS_FreeValue(ctx, ab_fn);
    JS_FreeValue(ctx, blob_obj);
    if (jsIsException(p_buf)) {
        const exc = JS_GetException(ctx);
        return fcMakeRejectedPromise(ctx, exc);
    }

    const range_opt = fcFindHeader(req_headers, "range");
    const url_v = jsNewString(ctx, blob_key);
    const mime_v = jsNewString(ctx, blob_mime);
    const has_r_v = jsBool(range_opt != null);
    const r_v = jsNewString(ctx, range_opt ?? "");
    let cb_data: [4]JSValue = [url_v, mime_v, has_r_v, r_v];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_blob_ab_then_cb, "onBlobBuf", 1, 0, 4, @ptrCast(&cb_data[0])) };
    JS_FreeValue(ctx, url_v);
    JS_FreeValue(ctx, mime_v);
    JS_FreeValue(ctx, has_r_v);
    JS_FreeValue(ctx, r_v);

    const then_fn = unsafe { JS_GetPropertyStr(ctx, p_buf, "then") };
    if (!JS_IsFunction(ctx, then_fn)) {
        JS_FreeValue(ctx, then_fn);
        JS_FreeValue(ctx, p_buf);
        JS_FreeValue(ctx, cb);
        return fcRejectTypeError(ctx, "Failed to fetch blob URL");
    }
    let targs: [1]JSValue = [cb];
    const res_p = JS_Call(ctx, then_fn, p_buf, 1, unsafe { @ptrCast(&targs[0]) });
    JS_FreeValue(ctx, then_fn);
    JS_FreeValue(ctx, p_buf);
    JS_FreeValue(ctx, cb);
    return res_p;
}

// ---------------------------------------------------------------------------
// Host HTTP Transport, Cookies, Extra Headers, CORS & Redirect Loop
// ---------------------------------------------------------------------------

fn fcCallRecordFetchHook(ctx: *JSContext, url: []const u8, mime: []const u8, method: []const u8, body_str: []const u8) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const rec_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_record_fetch") };
    defer JS_FreeValue(ctx, rec_fn);
    if (!JS_IsFunction(ctx, rec_fn)) return;
    const u_v = jsNewString(ctx, url);
    const m_v = jsNewString(ctx, mime);
    const mt_v = jsNewString(ctx, method);
    const b_v = jsNewString(ctx, body_str);
    let args: [4]JSValue = [u_v, m_v, mt_v, b_v];
    const r = JS_Call(ctx, rec_fn, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, u_v);
    JS_FreeValue(ctx, m_v);
    JS_FreeValue(ctx, mt_v);
    JS_FreeValue(ctx, b_v);
}

fn fcMergeExtraHeaders(ctx: *JSContext, alloc: std.mem.Allocator, list: *ManagedVec<FetchHeaderEntry>) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const extra_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_get_extra_headers") };
    defer JS_FreeValue(ctx, extra_fn);
    if (!JS_IsFunction(ctx, extra_fn)) return;

    let dummy: [1]JSValue = [jsUndefined()];
    const raw_val = JS_Call(ctx, extra_fn, jsUndefined(), 0, unsafe { @ptrCast(&dummy[0]) });
    defer JS_FreeValue(ctx, raw_val);
    if (raw_val.tag != JS_TAG_STRING) return;

    const raw_str = fcJsStrDup(ctx, raw_val, alloc);
    defer fcFreeSlice(alloc, raw_str);
    if (raw_str.len == 0) return;

    let c_str = OwnedBytes.init(alloc);
    c_str.appendSlice(raw_str) catch return;
    c_str.appendByte(0) catch return;

    let parsed = JS_ParseJSON(ctx, unsafe { @ptrCast(c_str.asSlice().ptr) }, raw_str.len, "<extra_headers>");
    if (jsIsException(parsed)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    defer JS_FreeValue(ctx, parsed);
    if (parsed.tag != JS_TAG_OBJECT) return;

    const params = unsafe { JS_GetPropertyStr(ctx, parsed, "params") };
    let target = if (params.tag == JS_TAG_OBJECT) params else JS_DupValue(ctx, parsed);
    JS_FreeValue(ctx, params);
    const hdrs_sub = unsafe { JS_GetPropertyStr(ctx, target, "headers") };
    if (hdrs_sub.tag == JS_TAG_OBJECT) {
        JS_FreeValue(ctx, target);
        target = hdrs_sub;
    } else {
        JS_FreeValue(ctx, hdrs_sub);
    }

    let tmp_list = ManagedVec<FetchHeaderEntry>.init(alloc);
    defer fcFreeHeaderEntries(alloc, &tmp_list);
    fcExtractHeadersFromJS(ctx, target, alloc, &tmp_list);
    JS_FreeValue(ctx, target);

    for (e_item of tmp_list.items) {
        if (!fcStartsWithIgnoreCase(e_item.name, "x-kitesurf-")) {
            fcSetOrUpdateHeader(alloc, list, e_item.name, e_item.value);
        }
    }
}

fn fcApplyCookieHeader(ctx: *JSContext, url: []const u8, credentials: []const u8, is_same_origin: bool, alloc: std.mem.Allocator, list: *ManagedVec<FetchHeaderEntry>) {
    const include_creds = std.mem.eql(u8, credentials, "include") || (std.mem.eql(u8, credentials, "same-origin") && is_same_origin);
    if (!include_creds) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cookie_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_get_cookie_header") };
    defer JS_FreeValue(ctx, cookie_fn);
    if (!JS_IsFunction(ctx, cookie_fn)) return;

    const u_v = jsNewString(ctx, url);
    let args: [1]JSValue = [u_v];
    const res = JS_Call(ctx, cookie_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, u_v);
    defer JS_FreeValue(ctx, res);
    if (res.tag == JS_TAG_STRING) {
        const ck = fcJsStrDup(ctx, res, alloc);
        if (ck.len > 0) {
            fcSetOrUpdateHeader(alloc, list, "cookie", ck);
        }
        fcFreeSlice(alloc, ck);
    }
}

fn fcSetCookieFromResponse(ctx: *JSContext, url: []const u8, val: []const u8) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_set_cookie") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    const u_v = jsNewString(ctx, url);
    const c_v = jsNewString(ctx, val);
    let args: [2]JSValue = [u_v, c_v];
    const r = JS_Call(ctx, fn_val, jsUndefined(), 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, u_v);
    JS_FreeValue(ctx, c_v);
}

fn fcCallHostHttp(
    ctx: *JSContext,
    url: []const u8,
    method: []const u8,
    body_str: []const u8,
    content_type: []const u8,
    headers_json: []const u8,
): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const http_req = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_request") };
    if (JS_IsFunction(ctx, http_req)) {
        const u_v = jsNewString(ctx, url);
        const m_v = jsNewString(ctx, method);
        const b_v = jsNewString(ctx, body_str);
        const ct_v = jsNewString(ctx, content_type);
        const h_v = jsNewString(ctx, headers_json);
        let args: [5]JSValue = [u_v, m_v, b_v, ct_v, h_v];
        const res = JS_Call(ctx, http_req, jsUndefined(), 5, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, u_v);
        JS_FreeValue(ctx, m_v);
        JS_FreeValue(ctx, b_v);
        JS_FreeValue(ctx, ct_v);
        JS_FreeValue(ctx, h_v);
        JS_FreeValue(ctx, http_req);
        return res;
    }
    JS_FreeValue(ctx, http_req);

    const http_get = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_get") };
    if (JS_IsFunction(ctx, http_get)) {
        const u_v = jsNewString(ctx, url);
        let args: [1]JSValue = [u_v];
        const res = JS_Call(ctx, http_get, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, u_v);
        JS_FreeValue(ctx, http_get);
        return res;
    }
    JS_FreeValue(ctx, http_get);
    return jsNull();
}

fn fcCallHostHttpAsync(
    ctx: *JSContext,
    url: []const u8,
    method: []const u8,
    headers_json: []const u8,
    body_str: []const u8,
): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const http_req_async = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_request_async") };
    if (JS_IsFunction(ctx, http_req_async)) {
        const u_v = jsNewString(ctx, url);
        const m_v = jsNewString(ctx, method);
        const h_v = jsNewString(ctx, headers_json);
        const b_v = jsNewString(ctx, body_str);
        let args: [4]JSValue = [u_v, m_v, h_v, b_v];
        const res = JS_Call(ctx, http_req_async, jsUndefined(), 4, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, u_v);
        JS_FreeValue(ctx, m_v);
        JS_FreeValue(ctx, h_v);
        JS_FreeValue(ctx, b_v);
        JS_FreeValue(ctx, http_req_async);
        if (jsIsException(res)) return res;
        if (res.tag == JS_TAG_OBJECT) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, res, "then") };
            const is_prom = JS_IsFunction(ctx, then_fn);
            JS_FreeValue(ctx, then_fn);
            if (is_prom) return res;
        }
        JS_FreeValue(ctx, res);
        return jsNull();
    }
    JS_FreeValue(ctx, http_req_async);
    return jsNull();
}

fn fcStringifyHeadersJson(ctx: *JSContext, list: []const FetchHeaderEntry, alloc: std.mem.Allocator): []u8 {
    const obj = fcHeadersListToJSObject(ctx, list);
    defer JS_FreeValue(ctx, obj);
    const json_v = JS_JSONStringify(ctx, obj, jsUndefined(), jsUndefined());
    defer JS_FreeValue(ctx, json_v);
    if (json_v.tag == JS_TAG_STRING) {
        return fcJsStrDup(ctx, json_v, alloc);
    }
    return fcAllocCopy(alloc, "{}");
}

enum PreflightResult {
    NotNeeded,
    Passed,
    Failed,
}

fn fcClearPreflightGrants(st: *const FetchAsyncState) {
    if (!st.needed_preflight) return;
    const part_key = if (st.doc_origin.len > 0) st.doc_origin else "null";
    clearPreflightCacheEntries(part_key, st.doc_origin, st.url);
}

fn fcRunCorsPreflight(
    ctx: *JSContext,
    url: []const u8,
    method: []const u8,
    origin: []const u8,
    credentials: []const u8,
    req_headers: []const FetchHeaderEntry,
    alloc: std.mem.Allocator,
): PreflightResult {
    let unsafe_names = ManagedVec<[]u8>.init(alloc);
    defer {
        for (u_item of unsafe_names.items) fcFreeSlice(alloc, u_item);
    }

    for (entry of req_headers) {
        if (std.ascii.eqlIgnoreCase(entry.name, "origin") ||
            std.ascii.eqlIgnoreCase(entry.name, "referer") ||
            std.ascii.eqlIgnoreCase(entry.name, "user-agent") ||
            std.ascii.eqlIgnoreCase(entry.name, "accept-encoding") ||
            std.ascii.eqlIgnoreCase(entry.name, "cookie") ||
            std.ascii.eqlIgnoreCase(entry.name, "host"))
        {
            continue;
        }
        if (isCorsUnsafeRequestHeader(entry.name, entry.value)) {
            const lower_n = fcToLowerAlloc(alloc, entry.name);
            let dup = false;
            for (existing of unsafe_names.items) {
                if (std.mem.eql(u8, existing, lower_n)) {
                    dup = true;
                    break;
                }
            }
            if (dup) {
                fcFreeSlice(alloc, lower_n);
            } else {
                unsafe_names.push(lower_n) catch fcFreeSlice(alloc, lower_n);
            }
        }
    }
    const has_unsafe = unsafe_names.items.len > 0;
    if (!needsPreflight(method, has_unsafe)) return PreflightResult.NotNeeded;

    // Sort CORS-unsafe request-header names lexicographically per Fetch spec
    if (unsafe_names.items.len > 1) {
        let si: usize = 1;
        while (si < unsafe_names.items.len) : (si += 1) {
            const key_s = unsafe_names.items[si];
            let sj: usize = si;
            while (sj > 0 && std.mem.order(u8, unsafe_names.items[sj - 1], key_s) == .gt) {
                unsafe_names.items[sj] = unsafe_names.items[sj - 1];
                sj -= 1;
            }
            unsafe_names.items[sj] = key_s;
        }
    }

    let acrh_buf = OwnedBytes.init(alloc);
    let idx_i: usize = 0;
    for (name_item of unsafe_names.items) {
        if (idx_i > 0) acrh_buf.appendSlice(",") catch {};
        acrh_buf.appendSlice(name_item) catch {};
        idx_i += 1;
    }
    const acrh_str = acrh_buf.asSlice();
    const cred_include = std.mem.eql(u8, credentials, "include");
    const now_ms = getHostMilliTimestamp();
    const part_key = if (origin.len > 0) origin else "null";

    if (preflightCacheLookup(part_key, origin, url, method, acrh_str, cred_include, now_ms)) {
        return PreflightResult.Passed;
    }

    let pf_hdrs = ManagedVec<FetchHeaderEntry>.init(alloc);
    defer fcFreeHeaderEntries(alloc, &pf_hdrs);
    fcSetOrUpdateHeader(alloc, &pf_hdrs, "origin", origin);
    fcSetOrUpdateHeader(alloc, &pf_hdrs, "access-control-request-method", method);
    if (acrh_str.len > 0) {
        fcSetOrUpdateHeader(alloc, &pf_hdrs, "access-control-request-headers", acrh_str);
    }
    if (ua := fcFindHeader(req_headers, "user-agent")) {
        fcSetOrUpdateHeader(alloc, &pf_hdrs, "user-agent", ua);
    }
    if (ref_hdr := fcFindHeader(req_headers, "referer")) {
        fcSetOrUpdateHeader(alloc, &pf_hdrs, "referer", ref_hdr);
    }
    fcSetOrUpdateHeader(alloc, &pf_hdrs, "__capsurf_no_redirect", "1");

    const pf_json = fcStringifyHeadersJson(ctx, pf_hdrs.items, alloc);
    defer fcFreeSlice(alloc, pf_json);

    const pf_raw = fcCallHostHttp(ctx, url, "OPTIONS", "", "", pf_json);
    defer JS_FreeValue(ctx, pf_raw);
    if (jsIsNull(pf_raw) || jsIsUndefined(pf_raw) || jsIsException(pf_raw)) {
        return PreflightResult.Failed;
    }

    if (pf_raw.tag != JS_TAG_STRING) return PreflightResult.Failed;
    const pf_s = fcJsStrDup(ctx, pf_raw, alloc);
    defer fcFreeSlice(alloc, pf_s);
    if (pf_s.len == 0 || pf_s[0] != '{') return PreflightResult.Failed;

    let c_pf = OwnedBytes.init(alloc);
    c_pf.appendSlice(pf_s) catch return PreflightResult.Failed;
    c_pf.appendByte(0) catch return PreflightResult.Failed;

    const meta = JS_ParseJSON(ctx, unsafe { @ptrCast(c_pf.asSlice().ptr) }, pf_s.len, "<preflight>");
    if (jsIsException(meta) || meta.tag != JS_TAG_OBJECT) {
        if (jsIsException(meta)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, meta);
        }
        return PreflightResult.Failed;
    }
    defer JS_FreeValue(ctx, meta);

    let st_f: f64 = 0;
    const st_val = unsafe { JS_GetPropertyStr(ctx, meta, "status") };
    const st_ok = JS_ToFloat64(ctx, &st_f, st_val) == 0;
    JS_FreeValue(ctx, st_val);
    if (!st_ok || st_f < 200.0 || st_f >= 300.0) return PreflightResult.Failed;

    const hdrs_obj = unsafe { JS_GetPropertyStr(ctx, meta, "headers") };
    defer JS_FreeValue(ctx, hdrs_obj);
    let resp_hdrs = ManagedVec<FetchHeaderEntry>.init(alloc);
    defer fcFreeHeaderEntries(alloc, &resp_hdrs);
    fcExtractHeadersFromJS(ctx, hdrs_obj, alloc, &resp_hdrs);

    const acao = fcFindHeader(resp_hdrs.items, "access-control-allow-origin") ?? "";
    const acam = fcFindHeader(resp_hdrs.items, "access-control-allow-methods") ?? "";
    const acah = fcFindHeader(resp_hdrs.items, "access-control-allow-headers") ?? "";
    const acac = fcFindHeader(resp_hdrs.items, "access-control-allow-credentials") ?? "";
    const acma = fcFindHeader(resp_hdrs.items, "access-control-max-age") ?? "0";
    if (!checkCorsResponseStrict(origin, acao, acac, cred_include)) {
        return PreflightResult.Failed;
    }
    if (!checkCorsPreflight(origin, method, acrh_str, acao, acam, acah, cred_include)) {
        return PreflightResult.Failed;
    }

    const ttl_sec = std.fmt.parseInt(u32, stripHttpWhitespace(acma), 10) catch 0;
    if (ttl_sec > 0) {
        preflightCacheStore(part_key, origin, url, cred_include, acam, acah, ttl_sec, now_ms);
    }
    return PreflightResult.Passed;
}

fn fcIsPrivateNetworkAllowed(ctx: *JSContext): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_allow_private_network") };
    defer JS_FreeValue(ctx, val);
    return jsToBool(ctx, val);
}

fn fcIsLoopbackProbeBlocked(ctx: *JSContext): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_block_loopback_probes") };
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val)) return false;
    return jsToBool(ctx, val);
}

fn fcEndsWithIgnoreCase(haystack: []const u8, suffix: []const u8): bool {
    if (haystack.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(haystack[haystack.len - suffix.len ..], suffix);
}

fn fcUrlHasLoopbackHost(url_or_origin: []const u8): bool {
    if (url_or_origin.len == 0) return false;
    const scheme_sep = std.mem.indexOf(u8, url_or_origin, "://") orelse return false;
    let rest = url_or_origin[scheme_sep + 3 ..];
    if (rest.len == 0) return false;

    let auth_end: usize = rest.len;
    let i: usize = 0;
    while (i < rest.len) : (i += 1) {
        const ch = rest[i];
        if (ch == '/' || ch == '?' || ch == '#') {
            auth_end = i;
            break;
        }
    }
    let authority = rest[0..auth_end];
    if (at_pos := std.mem.lastIndexOfScalar(u8, authority, '@')) {
        authority = authority[at_pos + 1 ..];
    }
    if (authority.len == 0) return false;

    let host = authority;
    if (authority[0] == '[') {
        if (rb := std.mem.indexOfScalar(u8, authority, ']')) {
            host = authority[0 .. rb + 1];
        }
    } else if (colon := std.mem.indexOfScalar(u8, authority, ':')) {
        host = authority[0..colon];
    }
    if (host.len > 1 && host[host.len - 1] == '.') {
        host = host[0 .. host.len - 1];
    }
    if (host.len == 0) return false;

    if (std.ascii.eqlIgnoreCase(host, "localhost")) return true;
    if (fcEndsWithIgnoreCase(host, ".localhost")) return true;
    if (std.mem.startsWith(u8, host, "127.")) return true;
    if (std.mem.eql(u8, host, "[::1]") || std.mem.eql(u8, host, "::1")) return true;
    if (std.mem.eql(u8, host, "0.0.0.0") || std.mem.eql(u8, host, "[::]") || std.mem.eql(u8, host, "[0:0:0:0:0:0:0:1]")) return true;
    return false;
}

struct DeviceProfileAddedHeaders {
    accept_language: bool = false,
    sec_ch_ua_platform: bool = false,
    sec_ch_ua_platform_version: bool = false,
    sec_ch_ua_arch: bool = false,
    sec_ch_ua_bitness: bool = false,
    device_memory: bool = false,
}

fn fcProfileSetStrHeader(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    list: *ManagedVec<FetchHeaderEntry>,
    prof: JSValue,
    prop_primary: cstr,
    prop_fallback: cstr?,
    hdr_lower: []const u8,
    quote_sf: bool,
): bool {
    if (fcFindHeader(list.items, hdr_lower) != null) return false;
    let val = unsafe { JS_GetPropertyStr(ctx, prof, prop_primary) };
    if ((jsIsUndefined(val) || jsIsNull(val)) && prop_fallback != null) {
        JS_FreeValue(ctx, val);
        val = unsafe { JS_GetPropertyStr(ctx, prof, prop_fallback.?) };
    }
    defer JS_FreeValue(ctx, val);
    if (val.tag != JS_TAG_STRING) return false;
    let slen: usize = 0;
    const cptr = unsafe { JS_ToCStringLen2(ctx, &slen, val, 0) } orelse return false;
    defer unsafe { JS_FreeCString(ctx, cptr); }
    if (slen == 0) return false;
    const raw_s = unsafe { cptr[0..slen] };
    if (!quote_sf || (raw_s.len >= 2 && raw_s[0] == '"' && raw_s[raw_s.len - 1] == '"')) {
        fcSetOrUpdateHeader(alloc, list, hdr_lower, raw_s);
        return true;
    }
    if (raw_s.len + 2 <= 128) {
        let qbuf: [128]u8 = undefined;
        qbuf[0] = '"';
        @memcpy(qbuf[1 .. 1 + raw_s.len], raw_s);
        qbuf[1 + raw_s.len] = '"';
        fcSetOrUpdateHeader(alloc, list, hdr_lower, qbuf[0 .. raw_s.len + 2]);
        return true;
    }
    return false;
}

fn fcApplyDeviceProfileHeaders(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    list: *ManagedVec<FetchHeaderEntry>,
): DeviceProfileAddedHeaders {
    let added = DeviceProfileAddedHeaders{};
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const prof = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_device_profile") };
    defer JS_FreeValue(ctx, prof);
    if (prof.tag != JS_TAG_OBJECT || jsIsNull(prof)) return added;

    added.accept_language = fcProfileSetStrHeader(ctx, alloc, list, prof, "acceptLanguage", "accept_language", "accept-language", false);
    added.sec_ch_ua_platform = fcProfileSetStrHeader(ctx, alloc, list, prof, "osName", "secChUaPlatform", "sec-ch-ua-platform", true);
    added.sec_ch_ua_platform_version = fcProfileSetStrHeader(ctx, alloc, list, prof, "osVersion", "secChUaPlatformVersion", "sec-ch-ua-platform-version", true);
    added.sec_ch_ua_arch = fcProfileSetStrHeader(ctx, alloc, list, prof, "arch", "secChUaArch", "sec-ch-ua-arch", true);
    added.sec_ch_ua_bitness = fcProfileSetStrHeader(ctx, alloc, list, prof, "bitness", "secChUaBitness", "sec-ch-ua-bitness", true);

    if (fcFindHeader(list.items, "device-memory") == null) {
        let mv = unsafe { JS_GetPropertyStr(ctx, prof, "mem") };
        if (jsIsUndefined(mv) || jsIsNull(mv)) {
            JS_FreeValue(ctx, mv);
            mv = unsafe { JS_GetPropertyStr(ctx, prof, "deviceMemory") };
        }
        defer JS_FreeValue(ctx, mv);
        if (!jsIsUndefined(mv) && !jsIsNull(mv)) {
            let mem_f: f64 = 0.0;
            if (unsafe { JS_ToFloat64(ctx, &mem_f, mv) } == 0 && std.math.isFinite(mem_f) && mem_f > 0.0) {
                let mbuf: [32]u8 = undefined;
                if (mem_f == @trunc(mem_f)) {
                    const mem_i = @as(i64, @intFromFloat(mem_f));
                    if (ms := std.fmt.bufPrint(mbuf[0..], "{d}", .{ mem_i }) catch null) {
                        fcSetOrUpdateHeader(alloc, list, "device-memory", ms);
                        added.device_memory = true;
                    }
                } else {
                    if (ms := std.fmt.bufPrint(mbuf[0..], "{d:.2}", .{ mem_f }) catch null) {
                        fcSetOrUpdateHeader(alloc, list, "device-memory", ms);
                        added.device_memory = true;
                    }
                }
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
    }
    return added;
}

fn fcRemoveDeviceProfileHeaders(
    alloc: std.mem.Allocator,
    list: *ManagedVec<FetchHeaderEntry>,
    added: DeviceProfileAddedHeaders,
) {
    if (added.device_memory) fcRemoveHeader(alloc, list, "device-memory");
    if (added.sec_ch_ua_bitness) fcRemoveHeader(alloc, list, "sec-ch-ua-bitness");
    if (added.sec_ch_ua_arch) fcRemoveHeader(alloc, list, "sec-ch-ua-arch");
    if (added.sec_ch_ua_platform_version) fcRemoveHeader(alloc, list, "sec-ch-ua-platform-version");
    if (added.sec_ch_ua_platform) fcRemoveHeader(alloc, list, "sec-ch-ua-platform");
    if (added.accept_language) fcRemoveHeader(alloc, list, "accept-language");
}

fn fcContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i..i + needle.len], needle)) return true;
    }
    return false;
}

fn fcIsResponseCacheableForImg(req_cache_mode: []const u8, resp_hdrs: []const FetchHeaderEntry): bool {
    if (std.mem.eql(u8, req_cache_mode, "no-store") ||
        std.mem.eql(u8, req_cache_mode, "no-cache") ||
        std.mem.eql(u8, req_cache_mode, "reload"))
    {
        return false;
    }
    if (cc := fcFindHeader(resp_hdrs, "cache-control")) {
        if (fcContainsIgnoreCase(cc, "no-store") ||
            fcContainsIgnoreCase(cc, "no-cache") ||
            fcContainsIgnoreCase(cc, "max-age=0"))
        {
            return false;
        }
    }
    return true;
}

fn fcCheckAndMarkImgRtCache(ctx: *JSContext, ctrl_win: JSValue, url: []const u8): bool {
    if (url.len == 0) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const target_win = if (ctrl_win.tag == JS_TAG_OBJECT && !jsIsNull(ctrl_win)) ctrl_win else global;
    let cache_obj = unsafe { JS_GetPropertyStr(ctx, target_win, "__capsurf_img_rt_cache") };
    if (cache_obj.tag != JS_TAG_OBJECT || jsIsNull(cache_obj)) {
        JS_FreeValue(ctx, cache_obj);
        cache_obj = JS_NewObject(ctx);
        if (cache_obj.tag != JS_TAG_OBJECT) return false;
        * = unsafe { JS_SetPropertyStr(ctx, target_win, "__capsurf_img_rt_cache", JS_DupValue(ctx, cache_obj)) };
    }
    defer JS_FreeValue(ctx, cache_obj);

    let key_buf: [2048]u8 = undefined;
    if (url.len >= key_buf.len) return false;
    std.mem.copyForwards(u8, key_buf[0..url.len], url);
    key_buf[url.len] = 0;
    const existing = unsafe { JS_GetPropertyStr(ctx, cache_obj, @ptrCast(&key_buf[0])) };
    const hit = jsToBool(ctx, existing);
    JS_FreeValue(ctx, existing);
    if (hit) return true;
    * = unsafe { JS_SetPropertyStr(ctx, cache_obj, @ptrCast(&key_buf[0]), jsBool(true)) };
    return false;
}

fn fcIsTimingAllowOriginAllowed(doc_origin: []const u8, tao_hdr: []const u8): bool {
    if (tao_hdr.len == 0) return false;
    let start: usize = 0;
    while (start <= tao_hdr.len) {
        let end = start;
        while (end < tao_hdr.len && tao_hdr[end] != ',') : (end += 1) {}
        let ts = start;
        let te = end;
        while (ts < te && (tao_hdr[ts] == ' ' || tao_hdr[ts] == '\t' || tao_hdr[ts] == '\r' || tao_hdr[ts] == '\n')) : (ts += 1) {}
        while (te > ts && (tao_hdr[te - 1] == ' ' || tao_hdr[te - 1] == '\t' || tao_hdr[te - 1] == '\r' || tao_hdr[te - 1] == '\n')) : (te -= 1) {}
        const token = tao_hdr[ts..te];
        if (std.mem.eql(u8, token, "*")) return true;
        if (doc_origin.len > 0 && !std.mem.eql(u8, doc_origin, "null") && std.mem.eql(u8, token, doc_origin)) {
            return true;
        }
        if (end >= tao_hdr.len) break;
        start = end + 1;
    }
    return false;
}

@c fn qjs_fc_deferred_rt_resolve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const owner_win = unsafe { func_data[0] };
    const url_v = unsafe { func_data[1] };
    const init_v = unsafe { func_data[2] };
    const proto_v = unsafe { func_data[3] };
    const ct_v = unsafe { func_data[4] };
    const resolve_fn = unsafe { func_data[5] };
    const resp = unsafe { func_data[6] };
    const bsize_v = unsafe { func_data[7] };
    const start_lo_v = unsafe { func_data[8] };
    const start_hi_v = unsafe { func_data[9] };
    const tao_allowed = (magic & 1) != 0;
    const sw_cross_origin = (magic & 2) != 0;

    let url_len: usize = 0;
    const url_p = JS_ToCStringLen2(ctx, &url_len, url_v, 0);
    defer if (url_p != null) JS_FreeCString(ctx, url_p);
    const url_s = if (url_p != null) unsafe { url_p.?[0..url_len] } else "";

    let init_len: usize = 0;
    const init_p = JS_ToCStringLen2(ctx, &init_len, init_v, 0);
    defer if (init_p != null) JS_FreeCString(ctx, init_p);
    const init_s = if (init_p != null) unsafe { init_p.?[0..init_len] } else "fetch";

    let proto_len: usize = 0;
    const proto_p = JS_ToCStringLen2(ctx, &proto_len, proto_v, 0);
    defer if (proto_p != null) JS_FreeCString(ctx, proto_p);
    const proto_s = if (proto_p != null) unsafe { proto_p.?[0..proto_len] } else "";

    let ct_len: usize = 0;
    const ct_p = JS_ToCStringLen2(ctx, &ct_len, ct_v, 0);
    defer if (ct_p != null) JS_FreeCString(ctx, ct_p);
    const ct_s = if (ct_p != null) unsafe { ct_p.?[0..ct_len] } else "";

    let bsize_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &bsize_f, bsize_v);
    const bsize: usize = if (bsize_f > 0.0) @as(usize, @intFromFloat(bsize_f)) else 0;

    let start_lo_f: f64 = 0.0;
    let start_hi_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &start_lo_f, start_lo_v);
    * = JS_ToFloat64(ctx, &start_hi_f, start_hi_v);
    const start_lo: u32 = @bitCast(@as(i32, @intFromFloat(start_lo_f)));
    const start_hi: u32 = @bitCast(@as(i32, @intFromFloat(start_hi_f)));
    const start_ns: u64 = (@as(u64, start_hi) << 32) | @as(u64, start_lo);

    recordResourceTimingForWindowWithContentTypeAndSwCrossOrigin(ctx, owner_win, url_s, init_s, start_ns, tao_allowed, bsize, proto_s, ct_s, sw_cross_origin);
    let rargs: [1]JSValue = [resp];
    const r = JS_Call(ctx, resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&rargs[0]) });
    if (jsIsException(r)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

fn fcResolveFetchState(ctx: *JSContext, st: *FetchAsyncState, resp: JSValue) {
    if (st.settled) {
        JS_FreeValue(ctx, resp);
        return;
    }
    st.settled = true;
    const g_init = JS_GetGlobalObject(ctx);
    const has_init = fcIsNonEmptyString(ctx, st.initiator_url);
    let prev_init = jsUndefined();
    if (has_init) {
        prev_init = unsafe { JS_GetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url") };
        if (jsIsException(prev_init)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            prev_init = jsUndefined();
        }
        * = unsafe { JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", JS_DupValue(ctx, st.initiator_url)) };
    }
    let next_hop_proto: []const u8 = "";
    if (!st.is_sw_response) {
        let p_end = st.url.len;
        if (qi := std.mem.indexOfAny(u8, st.url, "?#")) p_end = qi;
        next_hop_proto = if (std.mem.indexOf(u8, st.url[0..p_end], ".h2.") != null) "h2" else "http/1.1";
    }
    if (!st.is_navigation && !st.from_cache) {
        const init_type = if (st.initiator_type.len > 0) st.initiator_type else "fetch";
        const prom_ctor = unsafe { JS_GetPropertyStr(ctx, g_init, "Promise") };
        if (!jsIsException(prom_ctor) && prom_ctor.tag == JS_TAG_OBJECT) {
            const res_fn = unsafe { JS_GetPropertyStr(ctx, prom_ctor, "resolve") };
            if (JS_IsFunction(ctx, res_fn)) {
                const resolved_p = JS_Call(ctx, res_fn, prom_ctor, 0, unsafe { @ptrCast(&res_fn) });
                JS_FreeValue(ctx, res_fn);
                JS_FreeValue(ctx, prom_ctor);
                if (!jsIsException(resolved_p) && resolved_p.tag == JS_TAG_OBJECT) {
                    let fdata: [10]JSValue = [
                        st.sw_ctrl_win,
                        jsNewString(ctx, st.url),
                        jsNewString(ctx, init_type),
                        jsNewString(ctx, next_hop_proto),
                        jsNewString(ctx, st.response_content_type),
                        st.resolve_fn,
                        resp,
                        jsInt(@as(i32, @intCast(@min(st.body_size, 0x7fffffff)))),
                        jsInt(@as(i32, @bitCast(@as(u32, @truncate(st.start_mono_ns))))),
                        jsInt(@as(i32, @bitCast(@as(u32, @truncate(st.start_mono_ns >> 32))))),
                    ];
                    const magic_flags: i32 = (if (st.tao_allowed) @as(i32, 1) else @as(i32, 0)) | (if (st.sw_cross_origin) @as(i32, 2) else @as(i32, 0));
                    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fc_deferred_rt_resolve, "onDeferredRtResolve", 1, magic_flags, 10, @ptrCast(&fdata[0])) };
                    JS_FreeValue(ctx, fdata[1]);
                    JS_FreeValue(ctx, fdata[2]);
                    JS_FreeValue(ctx, fdata[3]);
                    JS_FreeValue(ctx, fdata[4]);
                    JS_FreeValue(ctx, fdata[7]);
                    JS_FreeValue(ctx, fdata[8]);
                    JS_FreeValue(ctx, fdata[9]);
                    const chained = fcChainThen(ctx, resolved_p, cb, jsUndefined());
                    JS_FreeValue(ctx, chained);
                    JS_FreeValue(ctx, resp);
                    if (has_init) {
                        * = unsafe { JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", prev_init) };
                    }
                    JS_FreeValue(ctx, g_init);
                    return;
                }
                if (jsIsException(resolved_p)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, resolved_p);
            } else {
                JS_FreeValue(ctx, res_fn);
                JS_FreeValue(ctx, prom_ctor);
            }
        } else {
            if (jsIsException(prom_ctor)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, prom_ctor);
        }
        recordResourceTimingForWindowWithContentTypeAndSwCrossOrigin(ctx, st.sw_ctrl_win, st.url, init_type, st.start_mono_ns, st.tao_allowed, st.body_size, next_hop_proto, st.response_content_type, st.sw_cross_origin);
    } else if (std.mem.eql(u8, st.initiator_type, "iframe") || std.mem.eql(u8, st.initiator_type, "document")) {
        if (st.url.len > 0 && !std.ascii.startsWithIgnoreCase(st.url, "about:") && !std.ascii.startsWithIgnoreCase(st.url, "data:")) {
            recordResourceTimingForWindowFull(ctx, st.sw_ctrl_win, st.url, "iframe", st.start_mono_ns, st.tao_allowed, st.body_size, next_hop_proto);
        }
    }
    if (has_init) {
        * = unsafe { JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", prev_init) };
    }
    JS_FreeValue(ctx, g_init);
    let args: [1]JSValue = [resp];
    const r = JS_Call(ctx, st.resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, resp);
}

fn fcRejectFetchState(ctx: *JSContext, st: *FetchAsyncState, err_val: JSValue) {
    if (st.settled) {
        JS_FreeValue(ctx, err_val);
        return;
    }
    st.settled = true;
    const g_init = JS_GetGlobalObject(ctx);
    const has_init = fcIsNonEmptyString(ctx, st.initiator_url);
    let prev_init = jsUndefined();
    if (has_init) {
        prev_init = unsafe { JS_GetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url") };
        if (jsIsException(prev_init)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            prev_init = jsUndefined();
        }
        * = unsafe { JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", JS_DupValue(ctx, st.initiator_url)) };
    }
    if (!st.is_navigation) {
        if (std.mem.eql(u8, st.initiator_type, "script") ||
            std.mem.eql(u8, st.initiator_type, "link") ||
            std.mem.eql(u8, st.initiator_type, "img") ||
            std.mem.eql(u8, st.initiator_type, "embed"))
        {
            if (st.url.len > 0 && !std.ascii.startsWithIgnoreCase(st.url, "about:") && !std.ascii.startsWithIgnoreCase(st.url, "data:")) {
                recordResourceTimingForWindow(ctx, st.sw_ctrl_win, st.url, st.initiator_type, st.start_mono_ns);
            }
        }
    } else if (std.mem.eql(u8, st.initiator_type, "iframe") || std.mem.eql(u8, st.initiator_type, "document")) {
        if (st.url.len > 0 && !std.ascii.startsWithIgnoreCase(st.url, "about:") && !std.ascii.startsWithIgnoreCase(st.url, "data:")) {
            recordResourceTiming(ctx, st.url, "iframe");
        }
    }
    if (has_init) {
        * = unsafe { JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", prev_init) };
    }
    JS_FreeValue(ctx, g_init);
    let args: [1]JSValue = [err_val];
    const r = JS_Call(ctx, st.reject_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_val);
}

fn fcRejectFetchStateTypeError(ctx: *JSContext, st: *FetchAsyncState, msg: []const u8) {
    fcRejectFetchState(ctx, st, fcMakeTypeErrorVal(ctx, msg));
}

fn fcPrepareFetchStep(ctx: *JSContext, st: *FetchAsyncState, alloc: std.mem.Allocator): ([]u8)? {
    if (st.settled) return null;
    if (fcIsSignalAborted(ctx, st.extra_val)) {
        fcRejectFetchState(ctx, st, fcMakeAbortReason(ctx, st.extra_val));
        return null;
    }
    if (!fcIsPrivateNetworkAllowed(ctx)) {
        const pna_initiator = if (st.doc_url.len > 0) st.doc_url else st.doc_origin;
        if (privateNetworkRefusal(st.url, pna_initiator)) {
            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: private network request blocked");
            return null;
        }
    }
    if (fcIsLoopbackProbeBlocked(ctx)) {
        const lb_initiator = if (st.doc_origin.len > 0 && !std.mem.eql(u8, st.doc_origin, "null")) st.doc_origin else st.doc_url;
        if (!fcUrlHasLoopbackHost(lb_initiator) && fcUrlHasLoopbackHost(st.url)) {
            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: loopback port-scan blocked");
            return null;
        }
    }
    if (!st.allow_url_credentials && std.mem.eql(u8, st.mode, "cors") && fcHasCredentialsInUrl(st.url)) {
        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: Request cannot be constructed from a URL that includes credentials");
        return null;
    }

    const is_cross = if (st.doc_origin.len == 0 || std.mem.eql(u8, st.doc_origin, "null")) true else isCrossOrigin(if (st.doc_url.len > 0) st.doc_url else st.doc_origin, st.url);
    const is_same = !is_cross;
    st.is_cross = is_cross;

    if (std.mem.eql(u8, st.mode, "same-origin") && is_cross) {
        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: same-origin mode violation");
        return null;
    }

    // Referrer calculation
    const ref_policy = parseReferrerPolicy(st.referrer_policy);
    let eff_referrer_empty = false;
    if (std.mem.eql(u8, st.referrer, "no-referrer") || std.mem.eql(u8, st.referrer, "")) {
        fcRemoveHeader(alloc, &st.headers_list, "referer");
        eff_referrer_empty = true;
    } else {
        const src_ref = if (std.mem.eql(u8, st.referrer, "about:client")) st.doc_url else st.referrer;
        if (src_ref.len > 0 && !std.mem.eql(u8, src_ref, "about:blank")) {
            const computed_ref = determineReferrer(src_ref, st.url, ref_policy);
            if (computed_ref.len > 0) {
                fcSetOrUpdateHeader(alloc, &st.headers_list, "referer", computed_ref);
            } else {
                fcRemoveHeader(alloc, &st.headers_list, "referer");
                eff_referrer_empty = true;
            }
        }
    }

    // Origin header for CORS / non-GET/HEAD
    const is_get_or_head = std.mem.eql(u8, st.method, "GET") || std.mem.eql(u8, st.method, "HEAD");
    const is_cors_req = !st.is_navigation && std.mem.eql(u8, st.mode, "cors");
    if (is_cors_req) {
        if (!is_same || !is_get_or_head) {
            if (fcFindHeader(st.headers_list.items, "origin") == null) {
                fcSetOrUpdateHeader(alloc, &st.headers_list, "origin", if (st.doc_origin.len > 0) st.doc_origin else "null");
            }
        }
    } else if (!is_get_or_head) {
        if (fcFindHeader(st.headers_list.items, "origin") == null) {
            const orig_val = if (eff_referrer_empty || st.doc_origin.len == 0) "null" else st.doc_origin;
            fcSetOrUpdateHeader(alloc, &st.headers_list, "origin", orig_val);
        }
    }

    fcCallRecordFetchHook(ctx, st.url, st.mime_type, st.method, st.body_bytes);
    fcApplyCookieHeader(ctx, st.url, st.credentials, is_same, alloc, &st.headers_list);

    st.needed_preflight = false;
    if (is_cors_req && is_cross) {
        const pf_res = fcRunCorsPreflight(ctx, st.url, st.method, st.doc_origin, st.credentials, st.headers_list.items, alloc);
        if (pf_res == PreflightResult.Passed) {
            st.needed_preflight = true;
        } else if (pf_res == PreflightResult.Failed) {
            st.needed_preflight = true;
            fcClearPreflightGrants(st);
            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: CORS preflight failed");
            return null;
        }
    }

    let added_cache_cc = false;
    let added_cache_pragma = false;
    if (std.mem.eql(u8, st.cache_mode, "no-store")) {
        if (fcFindHeader(st.headers_list.items, "cache-control") == null) {
            fcSetOrUpdateHeader(alloc, &st.headers_list, "cache-control", "no-store");
            added_cache_cc = true;
        }
    } else if (std.mem.eql(u8, st.cache_mode, "reload")) {
        if (fcFindHeader(st.headers_list.items, "cache-control") == null) {
            fcSetOrUpdateHeader(alloc, &st.headers_list, "cache-control", "no-cache");
            added_cache_cc = true;
        }
        if (fcFindHeader(st.headers_list.items, "pragma") == null) {
            fcSetOrUpdateHeader(alloc, &st.headers_list, "pragma", "no-cache");
            added_cache_pragma = true;
        }
    } else if (std.mem.eql(u8, st.cache_mode, "no-cache")) {
        if (fcFindHeader(st.headers_list.items, "cache-control") == null) {
            fcSetOrUpdateHeader(alloc, &st.headers_list, "cache-control", "max-age=0");
            added_cache_cc = true;
        }
    } else if (std.mem.eql(u8, st.cache_mode, "only-if-cached")) {
        if (fcFindHeader(st.headers_list.items, "cache-control") == null) {
            fcSetOrUpdateHeader(alloc, &st.headers_list, "cache-control", "only-if-cached");
            added_cache_cc = true;
        }
    }

    let added_cl = false;
    if (st.body_bytes.len > 0 && fcFindHeader(st.headers_list.items, "content-length") == null) {
        let cl_buf: [32]u8 = undefined;
        if (cl_str := std.fmt.bufPrint(cl_buf[0..], "{d}", .{ st.body_bytes.len }) catch null) {
            fcSetOrUpdateHeader(alloc, &st.headers_list, "content-length", cl_str);
            added_cl = true;
        }
    }

    let added_no_redirect = false;
    if (std.mem.eql(u8, st.redirect_mode, "manual") || std.mem.eql(u8, st.redirect_mode, "error")) {
        if (fcFindHeader(st.headers_list.items, "__capsurf_no_redirect") == null) {
            fcSetOrUpdateHeader(alloc, &st.headers_list, "__capsurf_no_redirect", "1");
            added_no_redirect = true;
        }
    }

    let added_creds_hdr = false;
    const eff_include_creds = std.mem.eql(u8, st.credentials, "include") ||
        (std.mem.eql(u8, st.credentials, "same-origin") && is_same);
    if (fcFindHeader(st.headers_list.items, "__capsurf_credentials") == null) {
        fcSetOrUpdateHeader(alloc, &st.headers_list, "__capsurf_credentials", if (eff_include_creds) "1" else "0");
        added_creds_hdr = true;
    }

    const dp_added = fcApplyDeviceProfileHeaders(ctx, alloc, &st.headers_list);

    const hdrs_json = fcStringifyHeadersJson(ctx, st.headers_list.items, alloc);
    fcRemoveDeviceProfileHeaders(alloc, &st.headers_list, dp_added);
    if (added_creds_hdr) fcRemoveHeader(alloc, &st.headers_list, "__capsurf_credentials");
    if (added_no_redirect) fcRemoveHeader(alloc, &st.headers_list, "__capsurf_no_redirect");
    if (added_cl) fcRemoveHeader(alloc, &st.headers_list, "content-length");
    if (added_cache_cc) fcRemoveHeader(alloc, &st.headers_list, "cache-control");
    if (added_cache_pragma) fcRemoveHeader(alloc, &st.headers_list, "pragma");
    return hdrs_json;
}

fn fcProcessFetchRawResponse(ctx: *JSContext, st: *FetchAsyncState, raw_resp: JSValue, alloc: std.mem.Allocator): i32 {
    if (st.settled) return 0;
    if (fcIsSignalAborted(ctx, st.extra_val)) {
        fcRejectFetchState(ctx, st, fcMakeAbortReason(ctx, st.extra_val));
        return 0;
    }
    if (jsIsException(raw_resp)) {
        fcClearPreflightGrants(st);
        const exc = JS_GetException(ctx);
        fcRejectFetchState(ctx, st, exc);
        return 0;
    }
    if (jsIsNull(raw_resp) || jsIsUndefined(raw_resp)) {
        fcClearPreflightGrants(st);
        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: network error");
        return 0;
    }

    if (raw_resp.tag != JS_TAG_STRING) {
        fcClearPreflightGrants(st);
        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: invalid host response");
        return 0;
    }

    const raw_s = fcJsStrDup(ctx, raw_resp, alloc);
    defer fcFreeSlice(alloc, raw_s);

    let is_json_meta = false;
    if (raw_s.len > 0 && raw_s[0] == '{') {
        let c_raw = OwnedBytes.init(alloc);
        c_raw.appendSlice(raw_s) catch {
            fcRejectFetchStateTypeError(ctx, st, "Out of memory");
            return 0;
        };
        c_raw.appendByte(0) catch {
            fcRejectFetchStateTypeError(ctx, st, "Out of memory");
            return 0;
        };
        const meta = JS_ParseJSON(ctx, unsafe { @ptrCast(c_raw.asSlice().ptr) }, raw_s.len, "<http_resp>");
        if (!jsIsException(meta) && meta.tag == JS_TAG_OBJECT) {
            let st_f: f64 = 0;
            const st_val = unsafe { JS_GetPropertyStr(ctx, meta, "status") };
            const has_st = JS_ToFloat64(ctx, &st_f, st_val) == 0;
            JS_FreeValue(ctx, st_val);
            const b64_val = unsafe { JS_GetPropertyStr(ctx, meta, "bodyBase64") };
            const has_b64 = b64_val.tag == JS_TAG_STRING;
            if (has_st && has_b64) {
                is_json_meta = true;
                const status_i: i32 = @as(i32, @intFromFloat(st_f));
                const status_u16: u16 = if (status_i >= 0 && status_i <= 65535) @as(u16, @intCast(status_i)) else 0;
                const st_text = fcGetPropStrDup(ctx, meta, "statusText", alloc);
                const resp_url_raw = fcGetPropStrDup(ctx, meta, "url", alloc);
                const final_url = if (resp_url_raw.len > 0) resp_url_raw else fcAllocCopy(alloc, st.url);
                if (resp_url_raw.len > 0) {} else fcFreeSlice(alloc, resp_url_raw);
                if (!fcIsPrivateNetworkAllowed(ctx)) {
                    const pna_initiator = if (st.doc_url.len > 0) st.doc_url else st.doc_origin;
                    if (privateNetworkRefusal(final_url, pna_initiator)) {
                        JS_FreeValue(ctx, b64_val);
                        JS_FreeValue(ctx, meta);
                        fcFreeSlice(alloc, st_text);
                        fcFreeSlice(alloc, final_url);
                        fcClearPreflightGrants(st);
                        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: private network request blocked");
                        return 0;
                    }
                }
                const final_is_cross = if (st.doc_origin.len == 0 || std.mem.eql(u8, st.doc_origin, "null")) true else isCrossOrigin(if (st.doc_url.len > 0) st.doc_url else st.doc_origin, final_url);

                const redir_val = unsafe { JS_GetPropertyStr(ctx, meta, "redirected") };
                const host_redir = jsToBool(ctx, redir_val);
                JS_FreeValue(ctx, redir_val);
                const resp_redirected = host_redir || st.redirected;

                const resp_hdrs_obj = unsafe { JS_GetPropertyStr(ctx, meta, "headers") };
                let resp_hdrs = ManagedVec<FetchHeaderEntry>.init(alloc);
                fcExtractHeadersFromJS(ctx, resp_hdrs_obj, alloc, &resp_hdrs);
                st.tao_allowed = fcIsTimingAllowOriginAllowed(st.doc_origin, fcFindHeader(resp_hdrs.items, "timing-allow-origin") ?? "");

                // Record Set-Cookie if present (only when credentials are included)
                const allow_set_cookie = std.mem.eql(u8, st.credentials, "include") ||
                    (std.mem.eql(u8, st.credentials, "same-origin") && !final_is_cross);
                if (allow_set_cookie) {
                    if (sc_val := fcFindHeader(resp_hdrs.items, "set-cookie")) {
                        fcSetCookieFromResponse(ctx, final_url, sc_val);
                    }
                }
                if (csd_val := fcFindHeader(resp_hdrs.items, "clear-site-data")) {
                    const has_storage = (std.mem.indexOf(u8, csd_val, "\"storage\"") != null) || (std.mem.indexOf(u8, csd_val, "\"*\"") != null);
                    if (has_storage) {
                        const g_csd = JS_GetGlobalObject(ctx);
                        const csd_fn = unsafe { JS_GetPropertyStr(ctx, g_csd, "__capsurf_sw_clear_site_data") };
                        if (JS_IsFunction(ctx, csd_fn)) {
                            const url_js = jsNewString(ctx, final_url);
                            let cargs: [1]JSValue = [url_js];
                            const cr = unsafe { JS_Call(ctx, csd_fn, g_csd, 1, @ptrCast(&cargs[0])) };
                            JS_FreeValue(ctx, url_js);
                            if (jsIsException(cr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, cr);
                        }
                        JS_FreeValue(ctx, csd_fn);
                        JS_FreeValue(ctx, g_csd);
                    }
                }

                // Redirect handling
                if (isRedirectStatus(status_u16)) {
                    if (std.mem.eql(u8, st.redirect_mode, "error")) {
                        fcFreeHeaderEntries(alloc, &resp_hdrs);
                        JS_FreeValue(ctx, resp_hdrs_obj);
                        JS_FreeValue(ctx, b64_val);
                        JS_FreeValue(ctx, meta);
                        fcFreeSlice(alloc, st_text);
                        fcFreeSlice(alloc, final_url);
                        fcClearPreflightGrants(st);
                        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: redirect mode is error");
                        return 0;
                    }
                    if (std.mem.eql(u8, st.redirect_mode, "manual")) {
                        const empty_h = JS_NewObject(ctx);
                        const op_redir = fcMakeFetchedResponse(ctx, jsNull(), 0, "", "", "opaqueredirect", false, empty_h);
                        JS_FreeValue(ctx, empty_h);
                        if (op_redir.tag == JS_TAG_OBJECT && !jsIsNull(op_redir)) {
                            const rh_obj = JS_NewObject(ctx);
                            if (loc_v := fcFindHeader(resp_hdrs.items, "location")) {
                                * = unsafe { JS_SetPropertyStr(ctx, rh_obj, "location", jsNewString(ctx, loc_v)) };
                            }
                            if (rp_v := fcFindHeader(resp_hdrs.items, "referrer-policy")) {
                                * = unsafe { JS_SetPropertyStr(ctx, rh_obj, "referrer-policy", jsNewString(ctx, rp_v)) };
                            }
                            * = unsafe { JS_DefinePropertyValueStr(ctx, op_redir, "_capsurf_redir_headers", rh_obj, JS_PROP_C_W_E) };
                        }
                        fcFreeHeaderEntries(alloc, &resp_hdrs);
                        JS_FreeValue(ctx, resp_hdrs_obj);
                        JS_FreeValue(ctx, b64_val);
                        JS_FreeValue(ctx, meta);
                        fcFreeSlice(alloc, st_text);
                        fcFreeSlice(alloc, final_url);
                        fcResolveFetchState(ctx, st, op_redir);
                        return 0;
                    }
                    if (loc_hdr := fcFindHeader(resp_hdrs.items, "location")) {
                        if (!st.is_navigation && st.is_cross && std.mem.eql(u8, st.mode, "cors")) {
                            const r_acao = fcFindHeader(resp_hdrs.items, "access-control-allow-origin") ?? "";
                            const r_acac = fcFindHeader(resp_hdrs.items, "access-control-allow-credentials") ?? "";
                            const r_creds = std.mem.eql(u8, st.credentials, "include");
                            if (!checkCorsResponseStrict(st.doc_origin, r_acao, r_acac, r_creds)) {
                                fcFreeHeaderEntries(alloc, &resp_hdrs);
                                JS_FreeValue(ctx, resp_hdrs_obj);
                                JS_FreeValue(ctx, b64_val);
                                JS_FreeValue(ctx, meta);
                                fcFreeSlice(alloc, st_text);
                                fcFreeSlice(alloc, final_url);
                                fcClearPreflightGrants(st);
                                fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: CORS redirect check failed");
                                return 0;
                            }
                        }
                        st.redirect_count += 1;
                        if (st.redirect_count > MAX_REDIRECT_COUNT) {
                            fcFreeHeaderEntries(alloc, &resp_hdrs);
                            JS_FreeValue(ctx, resp_hdrs_obj);
                            JS_FreeValue(ctx, b64_val);
                            JS_FreeValue(ctx, meta);
                            fcFreeSlice(alloc, st_text);
                            fcFreeSlice(alloc, final_url);
                            fcClearPreflightGrants(st);
                            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: too many redirects");
                            return 0;
                        }
                        const next_url_opt = fcResolveUrl(ctx, loc_hdr, st.url, alloc);
                        if (next_url_opt == null) {
                            fcFreeHeaderEntries(alloc, &resp_hdrs);
                            JS_FreeValue(ctx, resp_hdrs_obj);
                            JS_FreeValue(ctx, b64_val);
                            JS_FreeValue(ctx, meta);
                            fcFreeSlice(alloc, st_text);
                            fcFreeSlice(alloc, final_url);
                            fcClearPreflightGrants(st);
                            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: invalid redirect Location");
                            return 0;
                        }
                        const next_url = next_url_opt.?;
                        if (!fcStartsWithIgnoreCase(next_url, "http://") && !fcStartsWithIgnoreCase(next_url, "https://")) {
                            fcFreeSlice(alloc, next_url);
                            fcFreeHeaderEntries(alloc, &resp_hdrs);
                            JS_FreeValue(ctx, resp_hdrs_obj);
                            JS_FreeValue(ctx, b64_val);
                            JS_FreeValue(ctx, meta);
                            fcFreeSlice(alloc, st_text);
                            fcFreeSlice(alloc, final_url);
                            fcClearPreflightGrants(st);
                            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: invalid redirect scheme");
                            return 0;
                        }
                        if (std.mem.eql(u8, st.mode, "cors") && fcHasCredentialsInUrl(next_url)) {
                            fcFreeSlice(alloc, next_url);
                            fcFreeHeaderEntries(alloc, &resp_hdrs);
                            JS_FreeValue(ctx, resp_hdrs_obj);
                            JS_FreeValue(ctx, b64_val);
                            JS_FreeValue(ctx, meta);
                            fcFreeSlice(alloc, st_text);
                            fcFreeSlice(alloc, final_url);
                            fcClearPreflightGrants(st);
                            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: redirect URL contains credentials in cors mode");
                            return 0;
                        }

                        st.visited_urls.push(fcAllocCopy(alloc, st.url)) catch {};
                        let visited_views = ManagedVec<[]const u8>.init(alloc);
                        for (vu of st.visited_urls.items) visited_views.push(vu) catch {};
                        const is_loop = checkRedirectLoop(visited_views.items, next_url);
                        if (is_loop) {
                            fcFreeSlice(alloc, next_url);
                            fcFreeHeaderEntries(alloc, &resp_hdrs);
                            JS_FreeValue(ctx, resp_hdrs_obj);
                            JS_FreeValue(ctx, b64_val);
                            JS_FreeValue(ctx, meta);
                            fcFreeSlice(alloc, st_text);
                            fcFreeSlice(alloc, final_url);
                            fcClearPreflightGrants(st);
                            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: redirect loop detected");
                            return 0;
                        }

                        if (shouldStripAuthorizationOnRedirect(st.url, next_url)) {
                            fcRemoveHeader(alloc, &st.headers_list, "authorization");
                        }
                        if (shouldStripReferrerOnRedirect(st.url, next_url)) {
                            fcRemoveHeader(alloc, &st.headers_list, "referer");
                        }
                        // Tainted origin flag on cross-origin redirect chain
                        if (std.mem.eql(u8, st.doc_origin, "null") ||
                            (isCrossOrigin(st.doc_origin, st.url) && isCrossOrigin(st.url, next_url)))
                        {
                            fcFreeSlice(alloc, st.doc_origin);
                            st.doc_origin = fcAllocCopy(alloc, "null");
                            if (fcFindHeader(st.headers_list.items, "origin") != null) {
                                fcSetOrUpdateHeader(alloc, &st.headers_list, "origin", "null");
                            }
                        }
                        const next_m = computeNextMethod(status_u16, st.method);
                        if (shouldDiscardRequestBody(status_u16, st.method)) {
                            fcFreeSlice(alloc, st.body_bytes);
                            st.body_bytes = g_empty_u8[0..0];
                            fcFreeSlice(alloc, st.mime_type);
                            st.mime_type = g_empty_u8[0..0];
                            let hi: usize = 0;
                            while (hi < st.headers_list.items.len) {
                                if (isBodyRelatedHeader(st.headers_list.items[hi].name)) {
                                    fcFreeSlice(alloc, st.headers_list.items[hi].name);
                                    fcFreeSlice(alloc, st.headers_list.items[hi].value);
                                    * = st.headers_list.orderedRemove(hi);
                                } else {
                                    hi += 1;
                                }
                            }
                        }
                        const next_m_copy = fcAllocCopy(alloc, next_m);
                        fcFreeSlice(alloc, st.method);
                        st.method = next_m_copy;
                        fcFreeSlice(alloc, st.url);
                        st.url = next_url;
                        st.redirected = true;

                        fcFreeHeaderEntries(alloc, &resp_hdrs);
                        JS_FreeValue(ctx, resp_hdrs_obj);
                        JS_FreeValue(ctx, b64_val);
                        JS_FreeValue(ctx, meta);
                        fcFreeSlice(alloc, st_text);
                        fcFreeSlice(alloc, final_url);
                        return 1;
                    }
                }

fn fcOrbTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) : (start += 1) {}
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) : (end -= 1) {}
    return s[start..end];
}

fn fcOrbExtractMimeEssence(ct: []const u8, buf: []u8): []const u8 {
    let semi: usize = ct.len;
    let i: usize = 0;
    while (i < ct.len) : (i += 1) {
        if (ct[i] == ';') {
            semi = i;
            break;
        }
    }
    const trimmed = fcOrbTrimAscii(ct[0..semi]);
    let n: usize = 0;
    while (n < trimmed.len && n < buf.len) : (n += 1) {
        buf[n] = std.ascii.toLower(trimmed[n]);
    }
    return buf[0..n];
}

fn fcOrbHasUtf16Charset(ct: []const u8): bool {
    let i: usize = 0;
    while (i + 7 <= ct.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(ct[i..i + 7], "charset")) {
            let j = i + 7;
            while (j < ct.len && (ct[j] == ' ' || ct[j] == '\t')) : (j += 1) {}
            if (j < ct.len && ct[j] == '=') {
                j += 1;
                while (j < ct.len && (ct[j] == ' ' || ct[j] == '\t' || ct[j] == '"' || ct[j] == '\'')) : (j += 1) {}
                if (j + 6 <= ct.len && std.ascii.eqlIgnoreCase(ct[j..j + 6], "utf-16")) {
                    return true;
                }
            }
        }
    }
    return false;
}

fn fcOrbIsNosniff(resp_hdrs: []const FetchHeaderEntry): bool {
    const val = fcFindHeader(resp_hdrs, "x-content-type-options") ?? return false;
    const trimmed = fcOrbTrimAscii(val);
    return std.ascii.eqlIgnoreCase(trimmed, "nosniff");
}

fn fcOrbIsRangeNotStartingAtZero(resp_hdrs: []const FetchHeaderEntry): bool {
    const val = fcFindHeader(resp_hdrs, "content-range") ?? return false;
    const trimmed = fcOrbTrimAscii(val);
    if (trimmed.len < 6) return false;
    if (!std.ascii.eqlIgnoreCase(trimmed[0..6], "bytes ")) return false;
    let rest = fcOrbTrimAscii(trimmed[6..]);
    if (rest.len >= 2 && rest[0] == '0' && rest[1] == '-') return false;
    return true;
}

fn fcOrbIsNeverAllowedMime(essence: []const u8): bool {
    if (std.mem.startsWith(u8, essence, "font/")) return true;
    if (std.mem.eql(u8, essence, "application/font-woff")) return true;
    if (std.mem.eql(u8, essence, "application/vnd.ms-fontobject")) return true;
    return false;
}

fn fcOrbIsJsonMime(essence: []const u8): bool {
    if (std.mem.eql(u8, essence, "application/json")) return true;
    if (std.mem.eql(u8, essence, "text/json")) return true;
    if (std.mem.endsWith(u8, essence, "+json")) return true;
    return false;
}

fn fcOrbIsBlocklistedMime(essence: []const u8): bool {
    if (std.mem.eql(u8, essence, "text/html")) return true;
    if (std.mem.eql(u8, essence, "text/xml")) return true;
    if (std.mem.eql(u8, essence, "application/xml")) return true;
    if (fcOrbIsJsonMime(essence)) return true;
    if (std.mem.eql(u8, essence, "text/plain")) return true;
    if (std.mem.eql(u8, essence, "text/csv")) return true;
    if (std.mem.eql(u8, essence, "text/vtt")) return true;
    if (std.mem.endsWith(u8, essence, "+xml") && !std.mem.eql(u8, essence, "image/svg+xml")) return true;
    return false;
}

fn fcOrbIsValidJson(ctx: *JSContext, alloc: std.mem.Allocator, body: []const u8): bool {
    let s = body;
    if (s.len >= 3 && s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) {
        s = s[3..];
    }
    if (s.len == 0) return false;
    if (!std.unicode.utf8ValidateSlice(s)) return false;
    let c_buf = OwnedBytes.init(alloc);
    c_buf.appendSlice(s) catch return false;
    c_buf.appendByte(0) catch return false;
    const parsed = JS_ParseJSON(ctx, unsafe { @ptrCast(c_buf.asSlice().ptr) }, s.len, "<orb-json>");
    if (jsIsException(parsed)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    JS_FreeValue(ctx, parsed);
    return true;
}

fn fcOrbAppendUtf8Codepoint(list: *OwnedBytes, alloc: std.mem.Allocator, cp: u21): bool {
    * = alloc;
    let tmp: [4]u8 = undefined;
    const len = std.unicode.utf8Encode(cp, &tmp) catch return false;
    list.appendSlice(tmp[0..len]) catch return false;
    return true;
}

fn fcOrbIsValidJs(ctx: *JSContext, alloc: std.mem.Allocator, body: []const u8, has_utf16_charset: bool): bool {
    if (body.len == 0) return false;
    let utf8_list = OwnedBytes.init(alloc);

    let is_utf16 = false;
    let is_be = false;
    let start: usize = 0;

    if (body.len >= 2 && body[0] == 0xFF && body[1] == 0xFE) {
        is_utf16 = true;
        is_be = false;
        start = 2;
    } else if (body.len >= 2 && body[0] == 0xFE && body[1] == 0xFF) {
        is_utf16 = true;
        is_be = true;
        start = 2;
    } else if (has_utf16_charset) {
        is_utf16 = true;
        is_be = false;
        start = 0;
    } else if (body.len >= 3 && body[0] == 0xEF && body[1] == 0xBB && body[2] == 0xBF) {
        start = 3;
    }

    if (is_utf16) {
        let i = start;
        while (i + 1 < body.len) : (i += 2) {
            const cu: u16 = if (is_be)
                ((@as(u16, body[i]) << 8) | @as(u16, body[i + 1]))
            else
                (@as(u16, body[i]) | (@as(u16, body[i + 1]) << 8));
            if (cu >= 0xD800 && cu <= 0xDBFF && i + 3 < body.len) {
                const cu2: u16 = if (is_be)
                    ((@as(u16, body[i + 2]) << 8) | @as(u16, body[i + 3]))
                else
                    (@as(u16, body[i + 2]) | (@as(u16, body[i + 3]) << 8));
                if (cu2 >= 0xDC00 && cu2 <= 0xDFFF) {
                    const cp: u21 = @as(u21, 0x10000) + ((@as(u21, cu - 0xD800) << 10) | @as(u21, cu2 - 0xDC00));
                    if (!fcOrbAppendUtf8Codepoint(&utf8_list, alloc, cp)) return false;
                    i += 2;
                    continue;
                }
            }
            if (!fcOrbAppendUtf8Codepoint(&utf8_list, alloc, @as(u21, cu))) return false;
        }
    } else {
        const s = body[start..];
        if (std.unicode.utf8ValidateSlice(s)) {
            utf8_list.appendSlice(s) catch return false;
        } else {
            // ISO-8859-1 fallback
            for (b of s) {
                if (!fcOrbAppendUtf8Codepoint(&utf8_list, alloc, @as(u21, b))) return false;
            }
        }
    }

    if (utf8_list.items.len == 0) return false;
    utf8_list.appendByte(0) catch return false;
    const code_len = utf8_list.items.len - 1;
    const eval_res = unsafe { JS_Eval(ctx, utf8_list.items.ptr, code_len, "<orb>", 32) };
    if (jsIsException(eval_res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    JS_FreeValue(ctx, eval_res);
    return true;
}

fn fcShouldOrbBlock(ctx: *JSContext, alloc: std.mem.Allocator, status_i: i32, resp_hdrs: []const FetchHeaderEntry, body: []const u8): bool {
    const ct_raw = fcFindHeader(resp_hdrs, "content-type") ?? "";
    let mime_buf: [128]u8 = undefined;
    const essence = fcOrbExtractMimeEssence(ct_raw, &mime_buf);
    const is_nosniff = fcOrbIsNosniff(resp_hdrs);

    // Fetch ORB: missing/failure MIME type is only blocked when nosniff is set,
    // regardless of response status (e.g. 404 with no Content-Type).
    if (essence.len == 0) return is_nosniff;

    if (status_i < 200 || status_i >= 300) return true;
    if (status_i == 206 && fcOrbIsRangeNotStartingAtZero(resp_hdrs)) return true;

    if (is_nosniff) {
        if (fcOrbIsNeverAllowedMime(essence) || fcOrbIsBlocklistedMime(essence)) return true;
        return false;
    }

    if (fcOrbIsNeverAllowedMime(essence)) return true;
    if (fcOrbIsBlocklistedMime(essence)) {
        if (status_i == 206) return true;
        if (fcOrbIsJsonMime(essence) && fcOrbIsValidJson(ctx, alloc, body)) return true;
        if (fcOrbIsValidJs(ctx, alloc, body, fcOrbHasUtf16Charset(ct_raw))) return false;
        return true;
    }
    return false;
}

                if (!st.is_navigation && (st.is_cross || final_is_cross) && std.mem.eql(u8, st.mode, "no-cors")) {
                    let orb_buf = OwnedBytes.init(alloc);
                    const orb_is_null_body = (status_i == 204 || status_i == 205 || status_i == 304 || std.mem.eql(u8, st.method, "HEAD"));
                    if (!orb_is_null_body) {
                        const ob64_s = fcJsStrDup(ctx, b64_val, alloc);
                        if (ob64_s.len > 0) {
                            const odec_len = std.base64.standard.Decoder.calcSizeForSlice(ob64_s) catch 0;
                            if (odec_len > 0) {
                                orb_buf.reserve(odec_len) catch {};
                                if (orb_buf.capacity() >= odec_len) {
                                    orb_buf.len = odec_len;
                                    orb_buf.items = orb_buf.buf[0..odec_len];
                                    std.base64.standard.Decoder.decode(orb_buf.asMutSlice(), ob64_s) catch {
                                        orb_buf.clear();
                                    };
                                }
                            }
                        }
                        fcFreeSlice(alloc, ob64_s);
                    }
                    const orb_blocked = fcShouldOrbBlock(ctx, alloc, status_i, resp_hdrs.items, orb_buf.asSlice());

                    fcFreeHeaderEntries(alloc, &resp_hdrs);
                    JS_FreeValue(ctx, resp_hdrs_obj);
                    JS_FreeValue(ctx, b64_val);
                    JS_FreeValue(ctx, meta);
                    fcFreeSlice(alloc, st_text);
                    fcFreeSlice(alloc, final_url);
                    if (orb_blocked) {
                        fcClearPreflightGrants(st);
                        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: blocked by ORB");
                        return 0;
                    }
                    const empty_h = JS_NewObject(ctx);
                    const opaque_resp = fcMakeFetchedResponse(ctx, jsNull(), 0, "", "", "opaque", false, empty_h);
                    JS_FreeValue(ctx, empty_h);
                    fcResolveFetchState(ctx, st, opaque_resp);
                    return 0;
                }

                // CORS response check
                if (!st.is_navigation && final_is_cross && std.mem.eql(u8, st.mode, "cors")) {
                    const acao = fcFindHeader(resp_hdrs.items, "access-control-allow-origin") ?? "";
                    const acac = fcFindHeader(resp_hdrs.items, "access-control-allow-credentials") ?? "";
                    const eff_creds = std.mem.eql(u8, st.credentials, "include");
                    if (!checkCorsResponseStrict(st.doc_origin, acao, acac, eff_creds)) {
                        fcFreeHeaderEntries(alloc, &resp_hdrs);
                        JS_FreeValue(ctx, resp_hdrs_obj);
                        JS_FreeValue(ctx, b64_val);
                        JS_FreeValue(ctx, meta);
                        fcFreeSlice(alloc, st_text);
                        fcFreeSlice(alloc, final_url);
                        fcClearPreflightGrants(st);
                        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: CORS header 'Access-Control-Allow-Origin' missing");
                        return 0;
                    }
                }

                // Decode bodyBase64
                const is_null_body = (status_i == 204 || status_i == 205 || status_i == 304 || std.mem.eql(u8, st.method, "HEAD"));
                let body_js = jsNull();
                if (!is_null_body) {
                    const b64_s = fcJsStrDup(ctx, b64_val, alloc);
                    if (b64_s.len > 0) {
                        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                        if (dec_len > 0) {
                            let dec_buf = OwnedBytes.init(alloc);
                            dec_buf.reserve(dec_len) catch {};
                            if (dec_buf.capacity() >= dec_len) {
                                dec_buf.len = dec_len;
                                dec_buf.items = dec_buf.buf[0..dec_len];
                                std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_s) catch {};
                                st.body_size = dec_len;
                                body_js = JS_NewUint8ArrayCopy(ctx, dec_buf.asSlice().ptr, dec_len);
                            } else {
                                body_js = JS_NewUint8ArrayCopy(ctx, g_empty_u8[0..0].ptr, 0);
                            }
                        } else {
                            body_js = JS_NewUint8ArrayCopy(ctx, g_empty_u8[0..0].ptr, 0);
                        }
                    } else {
                        body_js = JS_NewUint8ArrayCopy(ctx, g_empty_u8[0..0].ptr, 0);
                    }
                    fcFreeSlice(alloc, b64_s);
                }

                if (!st.is_navigation &&
                    std.mem.eql(u8, st.initiator_type, "img") &&
                    std.mem.eql(u8, st.method, "GET") &&
                    status_i >= 200 && status_i < 300 &&
                    fcIsResponseCacheableForImg(st.cache_mode, resp_hdrs.items))
                {
                    st.from_cache = fcCheckAndMarkImgRtCache(ctx, st.sw_ctrl_win, st.url);
                }

                const res_type: []const u8 = if (!final_is_cross) "basic" else "cors";
                // Navigation responses need full headers (e.g. CSP frame-ancestors, Referrer-Policy).
                const hdr_res_type: []const u8 = if (st.is_navigation) "basic" else res_type;
                const eff_creds_resp = std.mem.eql(u8, st.credentials, "include");
                const filtered_hdrs_obj = fcBuildFilteredResponseHeadersObj(ctx, resp_hdrs.items, hdr_res_type, eff_creds_resp);
                const resp = fcMakeFetchedResponse(ctx, body_js, status_i, st_text, final_url, res_type, resp_redirected, filtered_hdrs_obj);
                if (rct := fcFindHeader(resp_hdrs.items, "content-type")) {
                    if (st.response_content_type.len > 0) fcFreeSlice(alloc, st.response_content_type);
                    st.response_content_type = fcAllocCopy(alloc, rct);
                }
                JS_FreeValue(ctx, filtered_hdrs_obj);
                JS_FreeValue(ctx, body_js);
                fcFreeHeaderEntries(alloc, &resp_hdrs);
                JS_FreeValue(ctx, resp_hdrs_obj);
                JS_FreeValue(ctx, b64_val);
                JS_FreeValue(ctx, meta);
                fcFreeSlice(alloc, st_text);
                fcFreeSlice(alloc, final_url);
                fcResolveFetchState(ctx, st, resp);
                return 0;
            }
            JS_FreeValue(ctx, b64_val);
            JS_FreeValue(ctx, meta);
        } else {
            if (jsIsException(meta)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, meta);
            }
        }
    }

    if (!is_json_meta) {
        if (st.is_cross) {
            if (std.mem.eql(u8, st.mode, "no-cors")) {
                const empty_h = JS_NewObject(ctx);
                const opaque_resp = fcMakeFetchedResponse(ctx, jsNull(), 0, "", "", "opaque", false, empty_h);
                JS_FreeValue(ctx, empty_h);
                fcResolveFetchState(ctx, st, opaque_resp);
                return 0;
            }
            fcClearPreflightGrants(st);
            fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: CORS header 'Access-Control-Allow-Origin' missing");
            return 0;
        }
        const hdrs_obj = JS_NewObject(ctx);
        if (st.mime_type.len > 0) {
            * = unsafe { JS_SetPropertyStr(ctx, hdrs_obj, "content-type", jsNewString(ctx, st.mime_type)) };
        }
        const body_js = if (std.mem.eql(u8, st.method, "HEAD")) jsNull() else jsNewString(ctx, raw_s);
        st.body_size = if (std.mem.eql(u8, st.method, "HEAD")) 0 else raw_s.len;
        const resp = fcMakeFetchedResponse(ctx, body_js, 200, "OK", st.url, "basic", st.redirected, hdrs_obj);
        JS_FreeValue(ctx, body_js);
        JS_FreeValue(ctx, hdrs_obj);
        fcResolveFetchState(ctx, st, resp);
        return 0;
    }
    return 0;
}

@c fn qjs_fetch_on_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const state_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(state_val, g_fetch_state_class_id);
    if (ptr == null) return jsUndefined();
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    if (!st.settled) {
        fcRejectFetchState(ctx, st, fcMakeAbortReason(ctx, st.extra_val));
    } else if (st.sw_stream_id > 0 && st.sw_stream_wid > 0) {
        const sid = st.sw_stream_id;
        const wid = st.sw_stream_wid;
        st.sw_stream_id = 0;
        st.sw_stream_wid = 0;
        const c_ctx = st.sw_host_ctx ?? ctx;
        const global = JS_GetGlobalObject(c_ctx);
        const cancel_fn = unsafe { JS_GetPropertyStr(c_ctx, global, "__capsurf_sw_stream_cancel") };
        if (JS_IsFunction(c_ctx, cancel_fn)) {
            let cargs: [3]JSValue = [jsInt(wid), jsInt(sid), jsNewString(c_ctx, "AbortError")];
            const cr = unsafe { JS_Call(c_ctx, cancel_fn, global, 3, @ptrCast(&cargs[0])) };
            JS_FreeValue(c_ctx, cargs[2]);
            if (jsIsException(cr)) {
                JS_FreeValue(c_ctx, JS_GetException(c_ctx));
            } else {
                JS_FreeValue(c_ctx, cr);
            }
        }
        JS_FreeValue(c_ctx, cancel_fn);
        JS_FreeValue(c_ctx, global);
    }
    return jsUndefined();
}

@c fn qjs_fetch_async_on_resolve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const state_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(state_val, g_fetch_state_class_id);
    if (ptr == null) return jsUndefined();
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    if (st.settled) return jsUndefined();
    const raw_resp = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const alloc = std.heap.c_allocator;
    const step_res = fcProcessFetchRawResponse(ctx, st, raw_resp, alloc);
    if (step_res == 1 && !st.settled) {
        fcDriveFetchStep(ctx, state_val, st, alloc);
    }
    return jsUndefined();
}

@c fn qjs_fetch_async_on_reject(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const state_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(state_val, g_fetch_state_class_id);
    if (ptr == null) return jsUndefined();
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    if (!st.settled) {
        fcClearPreflightGrants(st);
        fcRejectFetchStateTypeError(ctx, st, "Failed to fetch: network error");
    }
    return jsUndefined();
}

@c fn qjs_fetch_body_error_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const msg_val = unsafe { func_data[0] };
    const alloc = std.heap.c_allocator;
    const msg_s = fcJsStrDup(ctx, msg_val, alloc);
    defer fcFreeSlice(alloc, msg_s);
    return fcRejectTypeError(ctx, if (msg_s.len > 0) msg_s else "Stream error");
}

@c fn qjs_fetch_sw_on_resolve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const state_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(state_val, g_fetch_state_class_id);
    if (ptr == null) return jsUndefined();
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    if (st.settled) return jsUndefined();
    const sw_host_c = st.sw_host_ctx ?? ctx;
    const alloc = std.heap.c_allocator;

    if (argc >= 1) {
        const res = unsafe { argv[0] };
        if (res.tag == JS_TAG_OBJECT) {
            const responded_v = unsafe { JS_GetPropertyStr(ctx, res, "responded") };
            const responded = jsToBool(ctx, responded_v);
            JS_FreeValue(ctx, responded_v);
            if (responded) {
                const err_v = unsafe { JS_GetPropertyStr(ctx, res, "error") };
                if (err_v.tag == JS_TAG_STRING) {
                    const err_s = fcJsStrDup(ctx, err_v, alloc);
                    JS_FreeValue(ctx, err_v);
                    defer fcFreeSlice(alloc, err_s);
                    fcRejectFetchStateTypeError(sw_host_c, st, if (err_s.len > 0) err_s else "Failed to fetch");
                    return jsUndefined();
                }
                JS_FreeValue(ctx, err_v);

                const status_v = unsafe { JS_GetPropertyStr(ctx, res, "status") };
                const has_status = !jsIsUndefined(status_v) && !jsIsNull(status_v);
                if (!has_status) {
                    JS_FreeValue(ctx, status_v);
                    const raw_resp = unsafe { JS_GetPropertyStr(ctx, res, "response") };
                    if (raw_resp.tag == JS_TAG_OBJECT) {
                        st.is_sw_response = true;
                        fcResolveFetchState(sw_host_c, st, raw_resp);
                        return jsUndefined();
                    }
                    JS_FreeValue(ctx, raw_resp);
                } else {
                    let status_num: f64 = 200.0;
                    * = JS_ToFloat64(ctx, &status_num, status_v);
                    JS_FreeValue(ctx, status_v);

                    const global = JS_GetGlobalObject(ctx);
                    defer JS_FreeValue(ctx, global);
                    const resp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Response") };
                    defer JS_FreeValue(ctx, resp_ctor);
                    if (JS_IsFunction(ctx, resp_ctor)) {
                        const body_v = unsafe { JS_GetPropertyStr(ctx, res, "body") };
                        const init_obj = JS_NewObject(ctx);
                        const url_v = unsafe { JS_GetPropertyStr(ctx, res, "url") };
                        let rurl_owned: []u8 = [];
                        let rurl_is_owned = false;
                        if (url_v.tag == JS_TAG_STRING) {
                            rurl_owned = fcJsStrDup(ctx, url_v, alloc);
                            rurl_is_owned = true;
                            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "url", url_v) };
                        } else {
                            JS_FreeValue(ctx, url_v);
                            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "url", jsNewString(ctx, st.url)) };
                        }
                        defer {
                            if (rurl_is_owned) fcFreeSlice(alloc, rurl_owned);
                        }
                        const eff_url = if (rurl_owned.len > 0) rurl_owned else st.url;
                        const type_v = unsafe { JS_GetPropertyStr(ctx, res, "type") };
                        let sw_type_owned: []u8 = [];
                        let sw_type_is_owned = false;
                        if (type_v.tag == JS_TAG_STRING) {
                            sw_type_owned = fcJsStrDup(ctx, type_v, alloc);
                            sw_type_is_owned = true;
                        }
                        JS_FreeValue(ctx, type_v);
                        defer {
                            if (sw_type_is_owned) fcFreeSlice(alloc, sw_type_owned);
                        }
                        const status_u16: u16 = if (status_num >= 0.0 && status_num <= 65535.0) @as(u16, @intFromFloat(status_num)) else 0;
                        const redir_v = unsafe { JS_GetPropertyStr(ctx, res, "redirected") };
                        const raw_resp_redir = jsToBool(ctx, redir_v);
                        JS_FreeValue(ctx, redir_v);

                        if (std.mem.eql(u8, sw_type_owned, "opaqueredirect") && !std.mem.eql(u8, st.redirect_mode, "manual")) {
                            JS_FreeValue(ctx, body_v);
                            JS_FreeValue(ctx, init_obj);
                            fcRejectFetchStateTypeError(sw_host_c, st, "Failed to fetch: opaqueredirect response requires redirect mode 'manual'");
                            return jsUndefined();
                        }
                        if (raw_resp_redir && !std.mem.eql(u8, st.redirect_mode, "follow")) {
                            JS_FreeValue(ctx, body_v);
                            JS_FreeValue(ctx, init_obj);
                            fcRejectFetchStateTypeError(sw_host_c, st, "Failed to fetch: redirected response requires redirect mode 'follow'");
                            return jsUndefined();
                        }
                        if (isRedirectStatus(status_u16) && std.mem.eql(u8, st.redirect_mode, "error")) {
                            JS_FreeValue(ctx, body_v);
                            JS_FreeValue(ctx, init_obj);
                            fcRejectFetchStateTypeError(sw_host_c, st, "Failed to fetch: redirect mode is error");
                            return jsUndefined();
                        }
                        if (isRedirectStatus(status_u16) && std.mem.eql(u8, st.redirect_mode, "follow")) {
                            const rh_v = unsafe { JS_GetPropertyStr(ctx, res, "headers") };
                            if (rh_v.tag == JS_TAG_OBJECT) {
                                let redir_hdrs = ManagedVec<FetchHeaderEntry>.init(alloc);
                                defer fcFreeHeaderEntries(alloc, &redir_hdrs);
                                fcExtractHeadersFromJS(ctx, rh_v, alloc, &redir_hdrs);
                                JS_FreeValue(ctx, rh_v);
                                if (loc_hdr := fcFindHeader(redir_hdrs.items, "location")) {
                                    if (loc_hdr.len > 0) {
                                        if (st.redirect_count >= MAX_REDIRECT_COUNT) {
                                            JS_FreeValue(ctx, body_v);
                                            JS_FreeValue(ctx, init_obj);
                                            fcRejectFetchStateTypeError(sw_host_c, st, "Failed to fetch: too many redirects");
                                            return jsUndefined();
                                        }
                                        const next_url_opt = fcResolveUrl(ctx, loc_hdr, rurl_owned, alloc);
                                        if (next_url_opt == null) {
                                            JS_FreeValue(ctx, body_v);
                                            JS_FreeValue(ctx, init_obj);
                                            fcRejectFetchStateTypeError(sw_host_c, st, "Failed to fetch: invalid redirect Location");
                                            return jsUndefined();
                                        }
                                        const next_url = next_url_opt.?;
                                        if (!fcStartsWithIgnoreCase(next_url, "http://") && !fcStartsWithIgnoreCase(next_url, "https://")) {
                                            fcFreeSlice(alloc, next_url);
                                            JS_FreeValue(ctx, body_v);
                                            JS_FreeValue(ctx, init_obj);
                                            fcRejectFetchStateTypeError(sw_host_c, st, "Failed to fetch: invalid redirect scheme");
                                            return jsUndefined();
                                        }
                                        st.redirect_count += 1;
                                        if (shouldStripAuthorizationOnRedirect(st.url, next_url)) {
                                            fcRemoveHeader(alloc, &st.headers_list, "authorization");
                                        }
                                        if (shouldStripReferrerOnRedirect(st.url, next_url)) {
                                            fcRemoveHeader(alloc, &st.headers_list, "referer");
                                        }
                                        const next_m = computeNextMethod(status_u16, st.method);
                                        if (shouldDiscardRequestBody(status_u16, st.method)) {
                                            fcFreeSlice(alloc, st.body_bytes);
                                            st.body_bytes = g_empty_u8[0..0];
                                            fcFreeSlice(alloc, st.mime_type);
                                            st.mime_type = g_empty_u8[0..0];
                                            let hi: usize = 0;
                                            while (hi < st.headers_list.items.len) {
                                                if (isBodyRelatedHeader(st.headers_list.items[hi].name)) {
                                                    fcFreeSlice(alloc, st.headers_list.items[hi].name);
                                                    fcFreeSlice(alloc, st.headers_list.items[hi].value);
                                                    * = st.headers_list.orderedRemove(hi);
                                                } else {
                                                    hi += 1;
                                                }
                                            }
                                        }
                                        const next_m_copy = fcAllocCopy(alloc, next_m);
                                        fcFreeSlice(alloc, st.method);
                                        st.method = next_m_copy;
                                        fcFreeSlice(alloc, st.url);
                                        st.url = next_url;
                                        fcFreeSlice(alloc, st.sw_url);
                                        st.sw_url = g_empty_u8[0..0];
                                        st.redirected = true;
                                        JS_FreeValue(ctx, body_v);
                                        JS_FreeValue(ctx, init_obj);
                                        const sw_dispatch_ctx = st.sw_host_ctx ?? ctx;
                                        if (!fcTryDispatchSwFetch(sw_dispatch_ctx, state_val, st, st.sw_wid, st.sw_ctrl_win)) {
                                            fcDriveFetchStep(sw_host_c, state_val, st, alloc);
                                        }
                                        return jsUndefined();
                                    }
                                }
                            } else {
                                JS_FreeValue(ctx, rh_v);
                            }
                        }

                        const is_sw_opaque_redirect = std.mem.eql(u8, sw_type_owned, "opaqueredirect") ||
                            (std.mem.eql(u8, st.redirect_mode, "manual") && isRedirectStatus(status_u16));
                        const final_is_cross = if (st.doc_origin.len == 0 || std.mem.eql(u8, st.doc_origin, "null")) true else isCrossOrigin(if (st.doc_url.len > 0) st.doc_url else st.doc_origin, eff_url);
                        const eff_res_type: []const u8 = if (is_sw_opaque_redirect)
                            "opaqueredirect"
                        else if (std.mem.eql(u8, sw_type_owned, "cors"))
                            "cors"
                        else if (std.mem.eql(u8, sw_type_owned, "basic"))
                            "basic"
                        else if (std.mem.eql(u8, sw_type_owned, "opaque"))
                            "opaque"
                        else if (std.mem.eql(u8, sw_type_owned, "error"))
                            "error"
                        else if (final_is_cross && std.mem.eql(u8, st.mode, "cors"))
                            "cors"
                        else
                            "basic";
                        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "type", jsNewString(ctx, eff_res_type)) };
                        const resp_redir = if (is_sw_opaque_redirect) false else (raw_resp_redir || st.redirected);
                        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "redirected", jsBool(resp_redir)) };
                        let sw_has_content_type = false;
                        if (is_sw_opaque_redirect) {
                            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "status", jsInt(0)) };
                            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "statusText", jsNewString(ctx, "")) };
                            const empty_h = JS_NewObject(ctx);
                            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "headers", empty_h) };
                        } else {
                            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "status", jsInt(@as(i32, @intFromFloat(status_num)))) };
                            const stxt_v = unsafe { JS_GetPropertyStr(ctx, res, "statusText") };
                            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "statusText", stxt_v) };
                            const creds_include = std.mem.eql(u8, st.credentials, "include");
                            const hdrs_v = unsafe { JS_GetPropertyStr(ctx, res, "headers") };
                            if (hdrs_v.tag == JS_TAG_OBJECT) {
                                let resp_hdrs = ManagedVec<FetchHeaderEntry>.init(alloc);
                                defer fcFreeHeaderEntries(alloc, &resp_hdrs);
                                fcExtractHeadersFromJS(ctx, hdrs_v, alloc, &resp_hdrs);
                                sw_has_content_type = fcFindHeader(resp_hdrs.items, "content-type") != null;
                                st.tao_allowed = fcIsTimingAllowOriginAllowed(st.doc_origin, fcFindHeader(resp_hdrs.items, "timing-allow-origin") ?? "");
                                JS_FreeValue(ctx, hdrs_v);
                                const filtered_hdrs = fcBuildFilteredResponseHeadersObj(ctx, resp_hdrs.items, eff_res_type, creds_include);
                                * = unsafe { JS_SetPropertyStr(ctx, init_obj, "headers", filtered_hdrs) };
                            } else {
                                JS_FreeValue(ctx, hdrs_v);
                            }
                        }
                        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "_allowAnyStatus", jsBool(true)) };
                        const is_sw_null_body = is_sw_opaque_redirect || status_num == 204.0 || status_num == 205.0 || status_num == 304.0;
                        let body_arg = if (is_sw_null_body || jsIsUndefined(body_v)) jsNull() else body_v;
                        let owns_body_arg = false;
                        if (!is_sw_null_body) {
                            const sw_sid_v = unsafe { JS_GetPropertyStr(ctx, res, "swStreamId") };
                            let sw_sid: i32 = 0;
                            if (!jsIsException(sw_sid_v) && !jsIsUndefined(sw_sid_v) && !jsIsNull(sw_sid_v)) {
                                let sid_f: f64 = 0.0;
                                if (unsafe { JS_ToFloat64(ctx, &sid_f, sw_sid_v) } == 0 && sid_f > 0.0 && sid_f < 2147483647.0) {
                                    sw_sid = @as(i32, @intFromFloat(sid_f));
                                }
                            }
                            if (jsIsException(sw_sid_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sw_sid_v);
                            if (sw_sid > 0) {
                                let sw_swid: i32 = st.sw_wid;
                                const sw_swid_v = unsafe { JS_GetPropertyStr(ctx, res, "swStreamWid") };
                                if (!jsIsException(sw_swid_v) && !jsIsUndefined(sw_swid_v) && !jsIsNull(sw_swid_v)) {
                                    let swid_f: f64 = 0.0;
                                    if (unsafe { JS_ToFloat64(ctx, &swid_f, sw_swid_v) } == 0 && swid_f > 0.0 && swid_f < 2147483647.0) {
                                        sw_swid = @as(i32, @intFromFloat(swid_f));
                                    }
                                }
                                if (jsIsException(sw_swid_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sw_swid_v);
                                st.sw_stream_id = sw_sid;
                                st.sw_stream_wid = sw_swid;
                                if (host_ctx := st.sw_host_ctx) {
                                    if (host_ctx != ctx) {
                                        const hg = JS_GetGlobalObject(host_ctx);
                                        const cg = JS_GetGlobalObject(ctx);
                                        const p_fn = unsafe { JS_GetPropertyStr(host_ctx, hg, "__capsurf_sw_stream_pull") };
                                        if (JS_IsFunction(host_ctx, p_fn)) {
                                            unsafe { * = JS_SetPropertyStr(ctx, cg, "__capsurf_sw_stream_pull", JS_DupValue(ctx, p_fn)); }
                                        }
                                        JS_FreeValue(host_ctx, p_fn);
                                        const c_fn = unsafe { JS_GetPropertyStr(host_ctx, hg, "__capsurf_sw_stream_cancel") };
                                        if (JS_IsFunction(host_ctx, c_fn)) {
                                            unsafe { * = JS_SetPropertyStr(ctx, cg, "__capsurf_sw_stream_cancel", JS_DupValue(ctx, c_fn)); }
                                        }
                                        JS_FreeValue(host_ctx, c_fn);
                                        JS_FreeValue(ctx, cg);
                                        JS_FreeValue(host_ctx, hg);
                                    }
                                }
                                const mk_bridge_src =
                                    "(function(wid,sid){" ++
                                    "var g=globalThis;" ++
                                    "if(typeof ReadableStream!=='function')return null;" ++
                                    "if(!g.__capsurf_sw_stream_cbs){g.__capsurf_sw_stream_cbs=new Map();g.__capsurf_sw_stream_next_cb_id=1;}" ++
                                    "if(typeof g.__capsurf_sw_stream_deliver!=='function'){" ++
                                    "g.__capsurf_sw_stream_deliver=function(cbId,rawJson){" ++
                                    "var cb=g.__capsurf_sw_stream_cbs.get(cbId);if(!cb)return;" ++
                                    "g.__capsurf_sw_stream_cbs.delete(cbId);cb(rawJson);" ++
                                    "};}" ++
                                    "var _cancelled=false;" ++
                                    "return new ReadableStream({" ++
                                    "pull:function(ctrl){" ++
                                    "if(typeof g.__capsurf_debug_iframe_log==='function')g.__capsurf_debug_iframe_log('sw_st_pull wid='+wid+' sid='+sid+' fn='+(typeof g.__capsurf_sw_stream_pull));" ++
                                    "if(_cancelled||typeof g.__capsurf_sw_stream_pull!=='function'){ctrl.close();return;}" ++
                                    "return new Promise(function(resolve){" ++
                                    "var onDeliver=function(rawJson){" ++
                                    "if(typeof g.__capsurf_debug_iframe_log==='function')g.__capsurf_debug_iframe_log('sw_st_deliv raw='+String(rawJson));" ++
                                    "if(_cancelled){resolve();return;}" ++
                                    "var msg=null;try{msg=JSON.parse(String(rawJson||'{}'));}catch(e){ctrl.error(e);resolve();return;}" ++
                                    "if(msg&&msg.error){ctrl.error(new TypeError(msg.error));resolve();return;}" ++
                                    "if(!msg||msg.done){try{ctrl.close();}catch(_eC){}resolve();return;}" ++
                                    "if(Array.isArray(msg.value)&&msg.value.length>0){ctrl.enqueue(new Uint8Array(msg.value));resolve();return;}" ++
                                    "var cb2=g.__capsurf_sw_stream_next_cb_id++;" ++
                                    "g.__capsurf_sw_stream_cbs.set(cb2,onDeliver);" ++
                                    "g.__capsurf_sw_stream_pull(wid,sid,cb2,function(_id,rj){onDeliver(rj);});" ++
                                    "};" ++
                                    "var cbId=g.__capsurf_sw_stream_next_cb_id++;" ++
                                    "g.__capsurf_sw_stream_cbs.set(cbId,onDeliver);" ++
                                    "g.__capsurf_sw_stream_pull(wid,sid,cbId,function(_id,rj){onDeliver(rj);});" ++
                                    "});}," ++
                                    "cancel:function(reason){" ++
                                    "if(_cancelled)return;_cancelled=true;" ++
                                    "if(typeof g.__capsurf_sw_stream_cancel==='function'){" ++
                                    "g.__capsurf_sw_stream_cancel(wid,sid,reason===undefined?'':String(reason));}" ++
                                    "}});" ++
                                    "})\x00";
                                const mk_br = unsafe { JS_Eval(ctx, mk_bridge_src.ptr, mk_bridge_src.len - 1, "<sw-stream-bridge>", 0) };
                                if (JS_IsFunction(ctx, mk_br)) {
                                    let br_args: [2]JSValue = [jsInt(sw_swid), jsInt(sw_sid)];
                                    const br_stream = unsafe { JS_Call(ctx, mk_br, jsUndefined(), 2, @ptrCast(&br_args[0])) };
                                    if (!jsIsException(br_stream) && br_stream.tag == JS_TAG_OBJECT) {
                                        body_arg = br_stream;
                                        owns_body_arg = true;
                                    } else if (jsIsException(br_stream)) {
                                        const e_br = JS_GetException(ctx);
                                        std.debug.print("[SW_ST] br_stream EXC\n", .{});
                                        JS_FreeValue(ctx, e_br);
                                    } else {
                                        std.debug.print("[SW_ST] br_stream non-obj tag={d}\n", .{br_stream.tag});
                                        JS_FreeValue(ctx, br_stream);
                                    }
                                } else {
                                    std.debug.print("[SW_ST] mk_br NOT FN tag={d}\n", .{mk_br.tag});
                                }
                                if (jsIsException(mk_br)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, mk_br);
                            }
                        }
                        const b64_v = unsafe { JS_GetPropertyStr(ctx, res, "bodyBase64") };
                        if (!owns_body_arg && !is_sw_null_body && b64_v.tag == JS_TAG_STRING) {
                            const b64_s = fcJsStrDup(ctx, b64_v, alloc);
                            if (b64_s.len > 0) {
                                const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                                if (dec_len > 0) {
                                    let dec_buf = OwnedBytes.init(alloc);
                                    dec_buf.reserve(dec_len) catch {};
                                    if (dec_buf.capacity() >= dec_len) {
                                        dec_buf.len = dec_len;
                                        dec_buf.items = dec_buf.buf[0..dec_len];
                                        let decode_ok = true;
                                        std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_s) catch {
                                            decode_ok = false;
                                        };
                                        if (decode_ok) {
                                            st.body_size = dec_len;
                                            body_arg = JS_NewUint8ArrayCopy(ctx, dec_buf.asSlice().ptr, dec_len);
                                            owns_body_arg = true;
                                        }
                                    }
                                }
                            }
                            fcFreeSlice(alloc, b64_s);
                        }
                        JS_FreeValue(ctx, b64_v);
                        if (!owns_body_arg && !is_sw_null_body && body_v.tag == JS_TAG_STRING) {
                            const sw_b_s = fcJsStrDup(ctx, body_v, alloc);
                            st.body_size = sw_b_s.len;
                            fcFreeSlice(alloc, sw_b_s);
                        }
                        let rargs: [2]JSValue = [body_arg, init_obj];
                        const built = unsafe { JS_CallConstructor(ctx, resp_ctor, 2, @ptrCast(&rargs[0])) };
                        if (owns_body_arg) JS_FreeValue(ctx, body_arg);
                        JS_FreeValue(ctx, body_v);
                        JS_FreeValue(ctx, init_obj);
                        if (jsIsException(built)) {
                            const exc = JS_GetException(ctx);
                            fcRejectFetchState(sw_host_c, st, exc);
                            return jsUndefined();
                        }
                        if (!sw_has_content_type && !is_sw_null_body) {
                            const bh = unsafe { JS_GetPropertyStr(ctx, built, "headers") };
                            if (bh.tag == JS_TAG_OBJECT) {
                                const del_fn = unsafe { JS_GetPropertyStr(ctx, bh, "delete") };
                                if (JS_IsFunction(ctx, del_fn)) {
                                    let dargs: [1]JSValue = [jsNewString(ctx, "content-type")];
                                    const dr = JS_Call(ctx, del_fn, bh, 1, unsafe { @ptrCast(&dargs[0]) });
                                    JS_FreeValue(ctx, dargs[0]);
                                    JS_FreeValue(ctx, dr);
                                }
                                JS_FreeValue(ctx, del_fn);
                            }
                            JS_FreeValue(ctx, bh);
                        }
                        const body_err_v = unsafe { JS_GetPropertyStr(ctx, res, "bodyError") };
                        if (body_err_v.tag == JS_TAG_STRING) {
                            const be_s = fcJsStrDup(ctx, body_err_v, alloc);
                            const has_be = be_s.len > 0;
                            fcFreeSlice(alloc, be_s);
                            if (has_be) {
                                * = unsafe { JS_SetPropertyStr(ctx, built, "_bodyError", JS_DupValue(ctx, body_err_v)) };
                                let fdata: [1]JSValue = [body_err_v];
                                const text_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_body_error_cb, "text", 0, 0, 1, @ptrCast(&fdata[0])) };
                                const ab_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_body_error_cb, "arrayBuffer", 0, 0, 1, @ptrCast(&fdata[0])) };
                                const blob_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_body_error_cb, "blob", 0, 0, 1, @ptrCast(&fdata[0])) };
                                const json_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_body_error_cb, "json", 0, 0, 1, @ptrCast(&fdata[0])) };
                                * = unsafe { JS_SetPropertyStr(ctx, built, "text", text_fn) };
                                * = unsafe { JS_SetPropertyStr(ctx, built, "arrayBuffer", ab_fn) };
                                * = unsafe { JS_SetPropertyStr(ctx, built, "blob", blob_fn) };
                                * = unsafe { JS_SetPropertyStr(ctx, built, "json", json_fn) };
                                const mk_src = "(function(m){return typeof ReadableStream==='function'?new ReadableStream({start:function(c){c.error(new TypeError(m));}}):null;})\x00";
                                const mk_fn = unsafe { JS_Eval(ctx, mk_src.ptr, mk_src.len - 1, "<sw-body-err>", 0) };
                                if (JS_IsFunction(ctx, mk_fn)) {
                                    let bargs: [1]JSValue = [body_err_v];
                                    const err_stream = unsafe { JS_Call(ctx, mk_fn, jsUndefined(), 1, @ptrCast(&bargs[0])) };
                                    if (!jsIsException(err_stream) && !jsIsNull(err_stream) && !jsIsUndefined(err_stream)) {
                                        * = unsafe { JS_DefinePropertyValueStr(ctx, built, "body", err_stream, JS_PROP_C_W_E) };
                                    } else if (jsIsException(err_stream)) {
                                        const e_exc = JS_GetException(ctx);
                                        JS_FreeValue(ctx, e_exc);
                                    } else {
                                        JS_FreeValue(ctx, err_stream);
                                    }
                                } else if (jsIsException(mk_fn)) {
                                    const m_exc = JS_GetException(ctx);
                                    JS_FreeValue(ctx, m_exc);
                                }
                                JS_FreeValue(ctx, mk_fn);
                            }
                        }
                        JS_FreeValue(ctx, body_err_v);
                        const sw_ws_v = unsafe { JS_GetPropertyStr(ctx, res, "swWorkerStart") };
                        if (!jsIsException(sw_ws_v) && !jsIsUndefined(sw_ws_v) && !jsIsNull(sw_ws_v)) {
                            * = unsafe { JS_DefinePropertyValueStr(ctx, built, "_swWorkerStart", sw_ws_v, JS_PROP_C_W_E) };
                        } else {
                            if (jsIsException(sw_ws_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sw_ws_v);
                        }
                        const sw_fs_v = unsafe { JS_GetPropertyStr(ctx, res, "swFetchStart") };
                        if (!jsIsException(sw_fs_v) && !jsIsUndefined(sw_fs_v) && !jsIsNull(sw_fs_v)) {
                            * = unsafe { JS_DefinePropertyValueStr(ctx, built, "_swFetchStart", sw_fs_v, JS_PROP_C_W_E) };
                        } else {
                            if (jsIsException(sw_fs_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sw_fs_v);
                        }
                        if (is_sw_opaque_redirect) {
                            const redir_hdrs_v = unsafe { JS_GetPropertyStr(ctx, res, "_capsurf_redir_headers") };
                            if (!jsIsException(redir_hdrs_v) && redir_hdrs_v.tag == JS_TAG_OBJECT && !jsIsNull(redir_hdrs_v)) {
                                * = unsafe { JS_DefinePropertyValueStr(ctx, built, "_capsurf_redir_headers", redir_hdrs_v, JS_PROP_C_W_E) };
                            } else {
                                if (jsIsException(redir_hdrs_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, redir_hdrs_v);
                            }
                        }
                        if (final_is_cross || std.mem.eql(u8, eff_res_type, "opaque")) {
                            st.sw_cross_origin = true;
                        }
                        st.is_sw_response = true;
                        fcResolveFetchState(sw_host_c, st, built);
                        return jsUndefined();
                    }
                }
            }
        }
    }

    fcDriveFetchStep(sw_host_c, state_val, st, alloc);
    return jsUndefined();
}

@c fn qjs_fetch_sw_on_reject(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const state_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(state_val, g_fetch_state_class_id);
    if (ptr == null) return jsUndefined();
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    if (st.settled) return jsUndefined();
    const host_ctx = st.sw_host_ctx ?? ctx;
    fcDriveFetchStep(host_ctx, state_val, st, std.heap.c_allocator);
    return jsUndefined();
}

@c fn qjs_fetch_body_on_resolve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const state_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(state_val, g_fetch_state_class_id);
    if (ptr == null) return jsUndefined();
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    if (st.settled) return jsUndefined();
    const sw_host_c = st.sw_host_ctx ?? ctx;
    const alloc = std.heap.c_allocator;
    if (argc >= 1) {
        const u8_val = unsafe { argv[0] };
        if (extracted := webidlExtractBytes(ctx, u8_val, alloc)) {
            fcFreeSlice(alloc, st.body_bytes);
            st.body_bytes = extracted;
        }
    }
    if (!fcTryDispatchSwFetch(ctx, state_val, st, st.sw_wid, st.sw_ctrl_win)) {
        fcDriveFetchStep(ctx, state_val, st, alloc);
    }
    return jsUndefined();
}

@c fn qjs_fetch_body_on_reject(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const state_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(state_val, g_fetch_state_class_id);
    if (ptr == null) return jsUndefined();
    let st = unsafe { @as(*FetchAsyncState, @ptrCast(ptr.?)) };
    if (st.settled) return jsUndefined();
    if (argc >= 1) {
        fcRejectFetchState(ctx, st, JS_DupValue(ctx, unsafe { argv[0] }));
    } else {
        fcRejectFetchStateTypeError(ctx, st, "Failed to read request body stream");
    }
    return jsUndefined();
}

fn fcTryDispatchSwFetch(ctx: *JSContext, state_val: JSValue, st: *FetchAsyncState, sw_wid: i32, ctrl_win: JSValue): bool {
    if (sw_wid <= 0) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sw_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_host_fetch") };
    if (!JS_IsFunction(ctx, sw_fn)) {
        JS_FreeValue(ctx, sw_fn);
        return false;
    }
    st.sw_host_ctx = ctx;
    defer JS_FreeValue(ctx, sw_fn);

    const hdrs_obj = JS_NewObject(ctx);
    let name_zbuf: [256]u8 = [0; 256];
    for (entry of st.headers_list.items) {
        if (entry.name.len == 0 || entry.name.len >= name_zbuf.len) continue;
        if (std.ascii.eqlIgnoreCase(entry.name, "accept-encoding")) continue;
        std.mem.copyForwards(u8, name_zbuf[0..entry.name.len], entry.name);
        name_zbuf[entry.name.len] = 0;
        * = unsafe { JS_SetPropertyStr(ctx, hdrs_obj, @ptrCast(&name_zbuf[0]), jsNewString(ctx, entry.value)) };
    }
    const hdrs_json_val = JS_JSONStringify(ctx, hdrs_obj, jsUndefined(), jsUndefined());
    JS_FreeValue(ctx, hdrs_obj);
    let hdrs_json_str = jsNewString(ctx, "{}");
    if (!jsIsException(hdrs_json_val) && hdrs_json_val.tag == JS_TAG_STRING) {
        JS_FreeValue(ctx, hdrs_json_str);
        hdrs_json_str = hdrs_json_val;
    } else {
        if (jsIsException(hdrs_json_val)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        JS_FreeValue(ctx, hdrs_json_val);
    }

    const opts_obj = JS_NewObject(ctx);
    const eff_sw_mode: []const u8 = if (st.is_navigation) "navigate" else st.mode;
    const eff_sw_redirect: []const u8 = if (st.is_navigation) "manual" else st.redirect_mode;
    * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "mode", jsNewString(ctx, eff_sw_mode)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "credentials", jsNewString(ctx, st.credentials)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "redirect", jsNewString(ctx, eff_sw_redirect)) };
    if (!st.is_navigation) {
        * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "allowStream", jsBool(true)) };
    }
    const eff_sw_dest: []const u8 = if (std.mem.eql(u8, st.initiator_type, "img"))
        "image"
    else if (std.mem.eql(u8, st.initiator_type, "link") || std.mem.eql(u8, st.initiator_type, "stylesheet") || std.mem.eql(u8, st.initiator_type, "css"))
        "style"
    else if (std.mem.eql(u8, st.initiator_type, "script"))
        "script"
    else if (std.mem.eql(u8, st.initiator_type, "audio"))
        "audio"
    else if (std.mem.eql(u8, st.initiator_type, "video"))
        "video"
    else if (std.mem.eql(u8, st.initiator_type, "font"))
        "font"
    else if (std.mem.eql(u8, st.initiator_type, "iframe"))
        "iframe"
    else
        "";
    * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "destination", jsNewString(ctx, eff_sw_dest)) };
    if (st.cache_mode.len > 0) {
        * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "cache", jsNewString(ctx, st.cache_mode)) };
    }
    const alloc = std.heap.c_allocator;
    const integ_raw = fcGetPropStrDup(ctx, st.req_obj, "integrity", alloc);
    defer fcFreeSlice(alloc, integ_raw);
    if (integ_raw.len > 0) {
        * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "integrity", jsNewString(ctx, integ_raw)) };
    }
    const ka_v = unsafe { JS_GetPropertyStr(ctx, st.req_obj, "keepalive") };
    if (jsToBool(ctx, ka_v)) {
        * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "keepalive", jsBool(true)) };
    }
    JS_FreeValue(ctx, ka_v);
    const eff_sw_ref: []const u8 = if (std.mem.eql(u8, st.referrer, "about:client")) st.doc_url else if (std.mem.eql(u8, st.referrer, "no-referrer")) "" else st.referrer;
    * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "referrer", jsNewString(ctx, eff_sw_ref)) };
    if (st.referrer_policy.len > 0) {
        * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "referrerPolicy", jsNewString(ctx, st.referrer_policy)) };
    }
    if (st.is_navigation) {
        const alloc_cid_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_alloc_client_id") };
        if (JS_IsFunction(ctx, alloc_cid_fn)) {
            let cid_args: [1]JSValue = [jsNewString(ctx, st.url)];
            const rcid_res = JS_Call(ctx, alloc_cid_fn, global, 1, unsafe { @ptrCast(&cid_args[0]) });
            JS_FreeValue(ctx, cid_args[0]);
            if (jsIsException(rcid_res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                JS_FreeValue(ctx, rcid_res);
            } else if (rcid_res.tag == JS_TAG_STRING) {
                * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "resultingClientId", rcid_res) };
            } else {
                JS_FreeValue(ctx, rcid_res);
            }
        } else if (jsIsException(alloc_cid_fn)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        JS_FreeValue(ctx, alloc_cid_fn);
        if (st.is_reload_navigation) {
            * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "isReloadNavigation", jsBool(true)) };
        }
        if (st.is_history_navigation) {
            * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "isHistoryNavigation", jsBool(true)) };
        }
    }
    if (st.body_bytes.len > 0) {
        * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "body", jsNewString(ctx, st.body_bytes)) };
    }
    const opts_json_val = JS_JSONStringify(ctx, opts_obj, jsUndefined(), jsUndefined());
    JS_FreeValue(ctx, opts_obj);
    let opts_json_str = jsNewString(ctx, "{}");
    if (!jsIsException(opts_json_val) && opts_json_val.tag == JS_TAG_STRING) {
        JS_FreeValue(ctx, opts_json_str);
        opts_json_str = opts_json_val;
    } else {
        if (jsIsException(opts_json_val)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        JS_FreeValue(ctx, opts_json_val);
    }

    const url_v = jsNewString(ctx, if (st.sw_url.len > 0) st.sw_url else st.url);
    const method_v = jsNewString(ctx, st.method);
    const target_win = if (ctrl_win.tag == JS_TAG_OBJECT && !jsIsNull(ctrl_win)) ctrl_win else global;
    let cid_v = unsafe { JS_GetPropertyStr(ctx, target_win, "__capsurf_sw_client_id") };
    if (jsIsException(cid_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        JS_FreeValue(ctx, cid_v);
        cid_v = jsUndefined();
    }
    let has_cid = false;
    if (cid_v.tag == JS_TAG_STRING) {
        let clen: usize = 0;
        const cptr = JS_ToCStringLen2(ctx, &clen, cid_v, 0);
        if (cptr != null) {
            has_cid = clen > 0;
            JS_FreeCString(ctx, cptr);
        }
    }
    if (!has_cid) {
        JS_FreeValue(ctx, cid_v);
        cid_v = jsUndefined();
        const init_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_init_focus_tracking") };
        if (JS_IsFunction(ctx, init_fn)) {
            let init_args: [1]JSValue = [target_win];
            const res = JS_Call(ctx, init_fn, global, 1, unsafe { @ptrCast(&init_args[0]) });
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                JS_FreeValue(ctx, res);
            } else if (res.tag == JS_TAG_STRING) {
                cid_v = res;
            } else {
                JS_FreeValue(ctx, res);
                const re_v = unsafe { JS_GetPropertyStr(ctx, target_win, "__capsurf_sw_client_id") };
                if (jsIsException(re_v)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                    JS_FreeValue(ctx, re_v);
                } else if (re_v.tag == JS_TAG_STRING) {
                    cid_v = re_v;
                } else {
                    JS_FreeValue(ctx, re_v);
                }
            }
        } else if (jsIsException(init_fn)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        JS_FreeValue(ctx, init_fn);
        if (cid_v.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, cid_v);
            cid_v = jsNewString(ctx, "");
        }
    }
    let args: [6]JSValue = [jsInt(sw_wid), url_v, method_v, hdrs_json_str, cid_v, opts_json_str];
    const sw_prom = JS_Call(ctx, sw_fn, global, 6, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, url_v);
    JS_FreeValue(ctx, method_v);
    JS_FreeValue(ctx, hdrs_json_str);
    JS_FreeValue(ctx, cid_v);
    JS_FreeValue(ctx, opts_json_str);

    if (jsIsException(sw_prom)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        JS_FreeValue(ctx, sw_prom);
        return false;
    }
    if (sw_prom.tag != JS_TAG_OBJECT || jsIsNull(sw_prom)) {
        JS_FreeValue(ctx, sw_prom);
        return false;
    }
    const then_check = unsafe { JS_GetPropertyStr(ctx, sw_prom, "then") };
    const is_thenable = JS_IsFunction(ctx, then_check);
    JS_FreeValue(ctx, then_check);
    if (!is_thenable) {
        JS_FreeValue(ctx, sw_prom);
        return false;
    }

    let fdata: [1]JSValue = [state_val];
    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_sw_on_resolve, "onSwFetchResolve", 1, 0, 1, @ptrCast(&fdata[0])) };
    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_sw_on_reject, "onSwFetchReject", 1, 0, 1, @ptrCast(&fdata[0])) };
    const chained = fcChainThen(ctx, sw_prom, on_ok, on_err);
    JS_FreeValue(ctx, chained);
    return true;
}

fn fcDriveFetchStep(ctx: *JSContext, state_val: JSValue, st: *FetchAsyncState, alloc: std.mem.Allocator) {
    while (!st.settled) {
        const hdrs_opt = fcPrepareFetchStep(ctx, st, alloc);
        if (hdrs_opt == null) break;
        const hdrs_json = hdrs_opt.?;

        if (!st.upload_notified && st.body_bytes.len > 0 && JS_IsFunction(ctx, st.on_network_upload)) {
            st.upload_notified = true;
            const global_up = JS_GetGlobalObject(ctx);
            let up_args: [1]JSValue = [jsInt(@as(i32, @intCast(st.body_bytes.len)))];
            const up_res = JS_Call(ctx, st.on_network_upload, global_up, 1, unsafe { @ptrCast(&up_args[0]) });
            if (jsIsException(up_res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, up_res);
            }
            JS_FreeValue(ctx, global_up);
        }

        const async_prom = fcCallHostHttpAsync(ctx, st.url, st.method, hdrs_json, st.body_bytes);
        if (!jsIsNull(async_prom)) {
            fcFreeSlice(alloc, hdrs_json);
            if (jsIsException(async_prom)) {
                fcClearPreflightGrants(st);
                const exc = JS_GetException(ctx);
                fcRejectFetchState(ctx, st, exc);
                break;
            }
            let fdata: [1]JSValue = [state_val];
            const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_async_on_resolve, "onFetchResolve", 1, 0, 1, @ptrCast(&fdata[0])) };
            const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_async_on_reject, "onFetchReject", 1, 0, 1, @ptrCast(&fdata[0])) };
            const chained = fcChainThen(ctx, async_prom, on_ok, on_err);
            JS_FreeValue(ctx, chained);
            break;
        }

        const raw_resp = fcCallHostHttp(ctx, st.url, st.method, st.body_bytes, st.mime_type, hdrs_json);
        fcFreeSlice(alloc, hdrs_json);
        const step_res = fcProcessFetchRawResponse(ctx, st, raw_resp, alloc);
        JS_FreeValue(ctx, raw_resp);
        if (step_res == 0) break;
    }
}

fn fcExecuteHttpFetch(
    ctx: *JSContext,
    req_obj: JSValue,
    sig_val: JSValue,
    initial_url: []const u8,
    initial_method: []const u8,
    mode: []const u8,
    credentials: []const u8,
    redirect_mode: []const u8,
    referrer_policy_str: []const u8,
    req_referrer: []const u8,
    doc_url: []const u8,
    doc_origin: []const u8,
    cache_mode: []const u8,
    initial_body: []const u8,
    initial_mime: []const u8,
    req_headers: *ManagedVec<FetchHeaderEntry>,
    is_navigation: bool,
    is_reload_navigation: bool,
    is_history_navigation: bool,
    initiator_type: []const u8,
    sw_wid: i32,
    ctrl_win: JSValue,
    on_network_upload: JSValue,
    allow_url_credentials: bool,
): JSValue {
    const alloc = std.heap.c_allocator;
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const outer_promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(outer_promise)) return outer_promise;

    const state_val = JS_NewObjectClass(ctx, g_fetch_state_class_id);
    if (jsIsException(state_val)) {
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, outer_promise);
        return fcRejectTypeError(ctx, "Out of memory");
    }

    // QuickJS opaque state freed by qjs_fetch_state_finalizer
    let st = unsafe { alloc.create(FetchAsyncState) } catch {
        JS_FreeValue(ctx, state_val);
        JS_FreeValue(ctx, funcs[0]);
        JS_FreeValue(ctx, funcs[1]);
        JS_FreeValue(ctx, outer_promise);
        return fcRejectTypeError(ctx, "Out of memory");
    };

    let cloned_headers = ManagedVec<FetchHeaderEntry>.init(alloc);
    for (entry of req_headers.items) {
        cloned_headers.push(FetchHeaderEntry{
            name: fcAllocCopy(alloc, entry.name),
            value: fcAllocCopy(alloc, entry.value),
        }) catch {};
    }

    st.* = FetchAsyncState{
        req_obj: JS_DupValue(ctx, req_obj),
        resolve_fn: funcs[0],
        reject_fn: funcs[1],
        extra_val: JS_DupValue(ctx, sig_val),
        url: fcAllocCopy(alloc, fcStripFragment(initial_url)),
        method: fcAllocCopy(alloc, initial_method),
        mode: fcAllocCopy(alloc, mode),
        credentials: fcAllocCopy(alloc, credentials),
        redirect_mode: fcAllocCopy(alloc, redirect_mode),
        referrer_policy: fcAllocCopy(alloc, referrer_policy_str),
        referrer: fcAllocCopy(alloc, req_referrer),
        doc_origin: fcAllocCopy(alloc, doc_origin),
        doc_url: fcAllocCopy(alloc, doc_url),
        cache_mode: fcAllocCopy(alloc, cache_mode),
        body_bytes: fcAllocCopy(alloc, initial_body),
        mime_type: fcAllocCopy(alloc, initial_mime),
        response_content_type: g_empty_u8[0..0],
        headers_list: cloned_headers,
        visited_urls: ManagedVec<[]u8>.init(alloc),
        redirect_count: 0,
        range_header: g_empty_u8[0..0],
        has_range: false,
        redirected: false,
        is_cross: false,
        is_navigation: is_navigation,
        is_reload_navigation: is_reload_navigation,
        is_history_navigation: is_history_navigation,
        initiator_type: fcAllocCopy(alloc, initiator_type),
        initiator_url: fcCaptureInitiatorUrl(ctx),
        settled: false,
        from_cache: false,
        tao_allowed: false,
        body_size: 0,
        is_sw_response: false,
        sw_cross_origin: false,
        start_mono_ns: perfMonotonicNs(),
        sw_wid: sw_wid,
        sw_stream_id: 0,
        sw_stream_wid: 0,
        sw_host_ctx: if (sw_wid > 0) ctx else null,
        sw_ctrl_win: JS_DupValue(ctx, ctrl_win),
        sw_url: if (sw_wid > 0) fcAllocCopy(alloc, initial_url) else g_empty_u8[0..0],
        on_network_upload: JS_DupValue(ctx, on_network_upload),
        upload_notified: false,
        allow_url_credentials: allow_url_credentials,
        needed_preflight: false,
    };
    * = JS_SetOpaque(state_val, st);

    if (sig_val.tag == JS_TAG_OBJECT) {
        const add_ev = unsafe { JS_GetPropertyStr(ctx, sig_val, "addEventListener") };
        if (JS_IsFunction(ctx, add_ev)) {
            let cb_data: [1]JSValue = [state_val];
            const abort_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_on_abort, "onFetchAbort", 1, 0, 1, @ptrCast(&cb_data[0])) };
            const ev_name = jsNewString(ctx, "abort");
            let ev_args: [2]JSValue = [ev_name, abort_cb];
            const r = JS_Call(ctx, add_ev, sig_val, 2, unsafe { @ptrCast(&ev_args[0]) });
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, ev_name);
            JS_FreeValue(ctx, abort_cb);
        }
        JS_FreeValue(ctx, add_ev);
    }

    if (initial_body.len == 0 && rrRequestHasBodyStream(ctx, req_obj)) {
        const bytes_fn = unsafe { JS_GetPropertyStr(ctx, req_obj, "bytes") };
        if (JS_IsFunction(ctx, bytes_fn)) {
            let empty_args: [0]JSValue = [];
            const b_prom = JS_Call(ctx, bytes_fn, req_obj, 0, unsafe { @ptrCast(&empty_args) });
            JS_FreeValue(ctx, bytes_fn);
            if (!jsIsException(b_prom) && b_prom.tag == JS_TAG_OBJECT) {
                const then_fn = unsafe { JS_GetPropertyStr(ctx, b_prom, "then") };
                if (JS_IsFunction(ctx, then_fn)) {
                    let cb_data: [1]JSValue = [state_val];
                    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_body_on_resolve, "onBodyOk", 1, 0, 1, @ptrCast(&cb_data[0])) };
                    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_fetch_body_on_reject, "onBodyErr", 1, 0, 1, @ptrCast(&cb_data[0])) };
                    let targs: [2]JSValue = [on_ok, on_err];
                    const tr = JS_Call(ctx, then_fn, b_prom, 2, unsafe { @ptrCast(&targs[0]) });
                    JS_FreeValue(ctx, tr);
                    JS_FreeValue(ctx, on_ok);
                    JS_FreeValue(ctx, on_err);
                    JS_FreeValue(ctx, then_fn);
                    JS_FreeValue(ctx, b_prom);
                    JS_FreeValue(ctx, state_val);
                    return outer_promise;
                }
                JS_FreeValue(ctx, then_fn);
            }
            if (jsIsException(b_prom)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            JS_FreeValue(ctx, b_prom);
        } else {
            JS_FreeValue(ctx, bytes_fn);
        }
    }

    if (!fcTryDispatchSwFetch(ctx, state_val, st, sw_wid, ctrl_win)) {
        fcDriveFetchStep(ctx, state_val, st, alloc);
    }
    JS_FreeValue(ctx, state_val);
    return outer_promise;
}

// ---------------------------------------------------------------------------
// Core fetch(input, init) Entry Point
// ---------------------------------------------------------------------------

@c fn qjs_fetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return fcRejectTypeError(ctx, "Failed to execute 'fetch' on 'Window': 1 argument required, but only 0 present.");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    // 1. Construct new Request(input, init)
    const req_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Request") };
    if (!JS_IsFunction(ctx, req_ctor)) {
        JS_FreeValue(ctx, req_ctor);
        return fcRejectTypeError(ctx, "Request constructor is not available");
    }

    const alloc = std.heap.c_allocator;
    const input_val = unsafe { argv[0] };
    const init_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let resolved_input_val = jsUndefined();
    let owns_resolved_input = false;
    let resolved_init_val = jsUndefined();
    let owns_resolved_init = false;
    if (this_val.tag == JS_TAG_OBJECT) {
        const this_loc = unsafe { JS_GetPropertyStr(ctx, this_val, "location") };
        if (this_loc.tag == JS_TAG_OBJECT) {
            const base_href = fcGetPropStrDup(ctx, this_loc, "href", alloc);
            if (base_href.len > 0) {
                if (input_val.tag == JS_TAG_STRING) {
                    const raw_s = fcJsStrDup(ctx, input_val, alloc);
                    if (std.mem.indexOf(u8, raw_s, "://") == null) {
                        if (abs_u := fcResolveUrl(ctx, raw_s, base_href, alloc)) {
                            resolved_input_val = jsNewString(ctx, abs_u);
                            owns_resolved_input = true;
                            fcFreeSlice(alloc, abs_u);
                        }
                    }
                    fcFreeSlice(alloc, raw_s);
                }
                if (init_val.tag == JS_TAG_OBJECT) {
                    const init_ref_val = unsafe { JS_GetPropertyStr(ctx, init_val, "referrer") };
                    if (init_ref_val.tag == JS_TAG_STRING) {
                        const raw_ref = fcJsStrDup(ctx, init_ref_val, alloc);
                        const is_special_ref = raw_ref.len == 0 ||
                            std.mem.eql(u8, raw_ref, "no-referrer") ||
                            std.mem.eql(u8, raw_ref, "client") ||
                            std.mem.eql(u8, raw_ref, "about:client") ||
                            std.mem.indexOf(u8, raw_ref, "://") != null ||
                            std.mem.startsWith(u8, raw_ref, "about:") ||
                            std.mem.startsWith(u8, raw_ref, "data:") ||
                            std.mem.startsWith(u8, raw_ref, "blob:");
                        if (!is_special_ref) {
                            if (abs_ref := fcResolveUrl(ctx, raw_ref, base_href, alloc)) {
                                const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
                                const assign_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "assign") };
                                if (JS_IsFunction(ctx, assign_fn)) {
                                    const cloned = JS_NewObject(ctx);
                                    let assign_args: [2]JSValue = [cloned, init_val];
                                    const assign_res = unsafe { JS_Call(ctx, assign_fn, obj_ctor, 2, @ptrCast(&assign_args[0])) };
                                    if (jsIsException(assign_res)) {
                                        const exc = JS_GetException(ctx);
                                        JS_FreeValue(ctx, exc);
                                        JS_FreeValue(ctx, assign_res);
                                        JS_FreeValue(ctx, cloned);
                                    } else {
                                        JS_FreeValue(ctx, assign_res);
                                        * = unsafe { JS_SetPropertyStr(ctx, cloned, "referrer", jsNewString(ctx, abs_ref)) };
                                        resolved_init_val = cloned;
                                        owns_resolved_init = true;
                                    }
                                }
                                JS_FreeValue(ctx, assign_fn);
                                JS_FreeValue(ctx, obj_ctor);
                                fcFreeSlice(alloc, abs_ref);
                            }
                        }
                        fcFreeSlice(alloc, raw_ref);
                    }
                    JS_FreeValue(ctx, init_ref_val);
                }
            }
            fcFreeSlice(alloc, base_href);
        }
        JS_FreeValue(ctx, this_loc);
    }
    const ctor_input = if (owns_resolved_input) resolved_input_val else input_val;
    const ctor_init = if (owns_resolved_init) resolved_init_val else init_val;
    let ctor_args: [2]JSValue = [ctor_input, ctor_init];
    const ctor_argc: i32 = if (argc >= 2 && !jsIsUndefined(ctor_init)) 2 else 1;
    const req_obj = unsafe { JS_CallConstructor(ctx, req_ctor, ctor_argc, @ptrCast(&ctor_args[0])) };
    if (owns_resolved_input) JS_FreeValue(ctx, resolved_input_val);
    if (owns_resolved_init) JS_FreeValue(ctx, resolved_init_val);
    JS_FreeValue(ctx, req_ctor);
    if (jsIsException(req_obj)) {
        const exc = JS_GetException(ctx);
        return fcMakeRejectedPromise(ctx, exc);
    }
    defer JS_FreeValue(ctx, req_obj);

    // 2. Check signal.aborted
    const sig_val = unsafe { JS_GetPropertyStr(ctx, req_obj, "signal") };
    defer JS_FreeValue(ctx, sig_val);
    if (fcIsSignalAborted(ctx, sig_val)) {
        const reason = fcMakeAbortReason(ctx, sig_val);
        return fcMakeRejectedPromise(ctx, reason);
    }

    // 3. Extract Request fields
    const url_s = fcGetPropStrDup(ctx, req_obj, "url", alloc);
    defer fcFreeSlice(alloc, url_s);
    const method_raw = fcGetPropStrDup(ctx, req_obj, "method", alloc);
    defer fcFreeSlice(alloc, method_raw);
    const method_s = if (method_raw.len > 0) fcToUpperAlloc(alloc, method_raw) else fcAllocCopy(alloc, "GET");
    defer fcFreeSlice(alloc, method_s);

    if (isForbiddenMethod(method_s)) {
        return fcRejectTypeError(ctx, "Failed to execute 'fetch': forbidden method");
    }

    const mode_raw = fcGetPropStrDup(ctx, req_obj, "mode", alloc);
    defer fcFreeSlice(alloc, mode_raw);
    const mode_s = if (mode_raw.len > 0) fcAllocCopy(alloc, mode_raw) else fcAllocCopy(alloc, "cors");
    defer fcFreeSlice(alloc, mode_s);

    const cred_raw = fcGetPropStrDup(ctx, req_obj, "credentials", alloc);
    defer fcFreeSlice(alloc, cred_raw);
    const cred_s = if (cred_raw.len > 0) fcAllocCopy(alloc, cred_raw) else fcAllocCopy(alloc, "same-origin");
    defer fcFreeSlice(alloc, cred_s);

    const redir_raw = fcGetPropStrDup(ctx, req_obj, "redirect", alloc);
    defer fcFreeSlice(alloc, redir_raw);
    const redir_s = if (redir_raw.len > 0) fcAllocCopy(alloc, redir_raw) else fcAllocCopy(alloc, "follow");
    defer fcFreeSlice(alloc, redir_s);

    const cache_raw = fcGetPropStrDup(ctx, req_obj, "cache", alloc);
    defer fcFreeSlice(alloc, cache_raw);
    const cache_s = if (cache_raw.len > 0) fcAllocCopy(alloc, cache_raw) else fcAllocCopy(alloc, "default");
    defer fcFreeSlice(alloc, cache_s);

    const rp_s = fcGetPropStrDup(ctx, req_obj, "referrerPolicy", alloc);
    defer fcFreeSlice(alloc, rp_s);
    let ref_s = fcGetPropStrDup(ctx, req_obj, "referrer", alloc);
    defer fcFreeSlice(alloc, ref_s);
    // Preserve cross-origin stylesheet referrer for internal CSS image subresource fetches
    // (Request constructor downgrades cross-origin init.referrer to "about:client").
    if (std.mem.eql(u8, ref_s, "about:client") && argc >= 2 && init_val.tag == JS_TAG_OBJECT) {
        const ref_rt_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_resourceType") };
        if (ref_rt_v.tag == JS_TAG_STRING) {
            const ref_rt_s = fcJsStrDup(ctx, ref_rt_v, alloc);
            if (std.mem.eql(u8, ref_rt_s, "image")) {
                const raw_init_ref_v = unsafe { JS_GetPropertyStr(ctx, init_val, "referrer") };
                if (raw_init_ref_v.tag == JS_TAG_STRING) {
                    const raw_init_ref_s = fcJsStrDup(ctx, raw_init_ref_v, alloc);
                    if (fcStartsWithIgnoreCase(raw_init_ref_s, "http://") || fcStartsWithIgnoreCase(raw_init_ref_s, "https://")) {
                        fcFreeSlice(alloc, ref_s);
                        ref_s = raw_init_ref_s;
                    } else {
                        fcFreeSlice(alloc, raw_init_ref_s);
                    }
                }
                JS_FreeValue(ctx, raw_init_ref_v);
            }
            fcFreeSlice(alloc, ref_rt_s);
        }
        JS_FreeValue(ctx, ref_rt_v);
    }

    // 4. Collect & validate headers
    let req_headers = ManagedVec<FetchHeaderEntry>.init(alloc);
    defer fcFreeHeaderEntries(alloc, &req_headers);

    const nav_obj = unsafe { JS_GetPropertyStr(ctx, global, "navigator") };
    const ua_s = if (nav_obj.tag == JS_TAG_OBJECT) fcGetPropStrDup(ctx, nav_obj, "userAgent", alloc) else g_empty_u8[0..0];
    JS_FreeValue(ctx, nav_obj);
    fcSetOrUpdateHeader(alloc, &req_headers, "user-agent", if (ua_s.len > 0) ua_s else "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36");
    fcFreeSlice(alloc, ua_s);
    fcSetOrUpdateHeader(alloc, &req_headers, "accept", "*/*");
    fcSetOrUpdateHeader(alloc, &req_headers, "accept-language", "*");
    fcSetOrUpdateHeader(alloc, &req_headers, "accept-encoding", "gzip, deflate, br, zstd");

    fcMergeExtraHeaders(ctx, alloc, &req_headers);

    const req_hdrs_val = unsafe { JS_GetPropertyStr(ctx, req_obj, "headers") };
    if (req_hdrs_val.tag == JS_TAG_OBJECT) {
        let user_hdrs = ManagedVec<FetchHeaderEntry>.init(alloc);
        fcExtractHeadersFromJS(ctx, req_hdrs_val, alloc, &user_hdrs);
        for (uh of user_hdrs.items) {
            if (!isValidHeaderName(uh.name) || !isValidHeaderValue(uh.value)) {
                fcFreeHeaderEntries(alloc, &user_hdrs);
                JS_FreeValue(ctx, req_hdrs_val);
                return fcRejectTypeError(ctx, "Failed to execute 'fetch': invalid header");
            }
            if (!isForbiddenRequestHeader(uh.name, uh.value) && (!std.mem.eql(u8, mode_s, "no-cors") || isSafelistRequestHeader(uh.name, uh.value))) {
                fcSetOrUpdateHeader(alloc, &req_headers, uh.name, uh.value);
            }
        }
        fcFreeHeaderEntries(alloc, &user_hdrs);
    }
    JS_FreeValue(ctx, req_hdrs_val);

    // 5. Scheme dispatch: data: / blob: / about: / http(s):
    if (fcStartsWithIgnoreCase(url_s, "data:")) {
        return fcHandleDataUrl(ctx, url_s, method_s, false);
    }
    if (fcStartsWithIgnoreCase(url_s, "blob:")) {
        return fcHandleBlobUrl(ctx, req_obj, url_s, method_s, req_headers.items);
    }
    if (fcStartsWithIgnoreCase(url_s, "about:")) {
        if (std.mem.eql(u8, fcStripFragment(url_s), "about:blank")) {
            return fcRejectTypeError(ctx, "Failed to fetch: URL scheme \"about\" is not supported");
        }
        return fcRejectTypeError(ctx, "Failed to fetch: unsupported about: URL");
    }
    if (!fcStartsWithIgnoreCase(url_s, "http://") && !fcStartsWithIgnoreCase(url_s, "https://")) {
        return fcRejectTypeError(ctx, "Failed to fetch: unsupported URL scheme");
    }

    // 6. Extract body bytes (if any)
    let body_bytes: []u8 = g_empty_u8[0..0];
    defer fcFreeSlice(alloc, body_bytes);
    if (req_body := rrRequestGetBodyBytes(ctx, req_obj, alloc)) {
        body_bytes = req_body;
    } else {
        const body_prop = unsafe { JS_GetPropertyStr(ctx, req_obj, "_body") };
        if (!jsIsNull(body_prop) && !jsIsUndefined(body_prop)) {
            if (body_prop.tag == JS_TAG_STRING) {
                body_bytes = fcJsStrDup(ctx, body_prop, alloc);
            } else if (extracted := webidlExtractBytes(ctx, body_prop, alloc)) {
                body_bytes = extracted;
            }
        }
        JS_FreeValue(ctx, body_prop);
    }

    const mime_s = fcFindHeader(req_headers.items, "content-type") ?? "";
    const loc_info = fcGetWindowLocation(ctx, this_val, alloc);
    defer fcFreeSlice(alloc, loc_info.href);
    defer fcFreeSlice(alloc, loc_info.origin);

    let is_navigation = false;
    let is_reload_navigation = false;
    let is_history_navigation = false;
    let allow_url_credentials = false;
    let initiator_type_s: []u8 = g_empty_u8[0..0];
    defer fcFreeSlice(alloc, initiator_type_s);
    let on_network_upload_v = jsUndefined();
    defer JS_FreeValue(ctx, on_network_upload_v);
    if (argc >= 2 && init_val.tag == JS_TAG_OBJECT) {
        const nav_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_isNavigation") };
        is_navigation = jsToBool(ctx, nav_v);
        JS_FreeValue(ctx, nav_v);
        const reload_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_isReloadNavigation") };
        is_reload_navigation = jsToBool(ctx, reload_v);
        JS_FreeValue(ctx, reload_v);
        const hist_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_isHistoryNavigation") };
        is_history_navigation = jsToBool(ctx, hist_v);
        JS_FreeValue(ctx, hist_v);
        const auc_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_allowUrlCredentials") };
        allow_url_credentials = jsToBool(ctx, auc_v);
        JS_FreeValue(ctx, auc_v);
        const rt_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_resourceType") };
        if (rt_v.tag == JS_TAG_STRING) {
            initiator_type_s = fcJsStrDup(ctx, rt_v, alloc);
        }
        JS_FreeValue(ctx, rt_v);
        const nu_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_onNetworkUpload") };
        if (JS_IsFunction(ctx, nu_v)) {
            on_network_upload_v = nu_v;
        } else {
            if (jsIsException(nu_v)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, nu_v);
            }
        }
    }

    // Minimal Mixed Content check (block http:// subresource fetches from https:// documents/workers).
    if (!is_navigation &&
        (fcStartsWithIgnoreCase(loc_info.origin, "https://") || fcStartsWithIgnoreCase(loc_info.href, "https://")) &&
        fcStartsWithIgnoreCase(url_s, "http://"))
    {
        const rest = url_s["http://".len..];
        let host_end = rest.len;
        if (p := std.mem.indexOfAny(u8, rest, "/?#:")) {
            host_end = p;
        }
        const host = rest[0..host_end];
        const is_loopback = std.ascii.eqlIgnoreCase(host, "localhost") ||
            std.mem.eql(u8, host, "127.0.0.1") ||
            std.mem.eql(u8, host, "[::1]") ||
            std.mem.eql(u8, host, "::1") ||
            std.ascii.endsWithIgnoreCase(host, ".localhost");
        if (!is_loopback) {
            return fcRejectTypeError(ctx, "Failed to fetch: Mixed Content blocked");
        }
    }
    const initiator_type: []const u8 = if (initiator_type_s.len == 0)
        "fetch"
    else if (std.mem.eql(u8, initiator_type_s, "xhr"))
        "xmlhttprequest"
    else if (std.mem.eql(u8, initiator_type_s, "stylesheet"))
        "link"
    else
        initiator_type_s;

    let sw_wid: i32 = 0;
    const ctrl_win = if (this_val.tag == JS_TAG_OBJECT) this_val else global;
    if (!is_navigation) {
        const cwid_v = unsafe { JS_GetPropertyStr(ctx, ctrl_win, "__capsurf_sw_controller_wid") };
        if (!jsIsException(cwid_v) && !jsIsUndefined(cwid_v) && !jsIsNull(cwid_v)) {
            let cwid_f: f64 = 0.0;
            if (JS_ToFloat64(ctx, &cwid_f, cwid_v) == 0 && cwid_f > 0.0) {
                sw_wid = @as(i32, @intFromFloat(cwid_f));
            }
        }
        if (jsIsException(cwid_v)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, cwid_v);
        }
        if (sw_wid <= 0) {
            const nav_v = unsafe { JS_GetPropertyStr(ctx, ctrl_win, "navigator") };
            if (!jsIsException(nav_v) && nav_v.tag == JS_TAG_OBJECT && !jsIsNull(nav_v)) {
                const swc_v = unsafe { JS_GetPropertyStr(ctx, nav_v, "serviceWorker") };
                if (!jsIsException(swc_v) && swc_v.tag == JS_TAG_OBJECT && !jsIsNull(swc_v)) {
                    const ctrl_v = unsafe { JS_GetPropertyStr(ctx, swc_v, "controller") };
                    if (!jsIsException(ctrl_v) && ctrl_v.tag == JS_TAG_OBJECT && !jsIsNull(ctrl_v)) {
                        const wid_v = unsafe { JS_GetPropertyStr(ctx, ctrl_v, "_sw_worker_id") };
                        if (!jsIsException(wid_v) && !jsIsUndefined(wid_v) && !jsIsNull(wid_v)) {
                            let wid_f: f64 = 0.0;
                            if (JS_ToFloat64(ctx, &wid_f, wid_v) == 0 && wid_f > 0.0) {
                                sw_wid = @as(i32, @intFromFloat(wid_f));
                            }
                        }
                        if (jsIsException(wid_v)) {
                            const exc = JS_GetException(ctx);
                            JS_FreeValue(ctx, exc);
                        } else {
                            JS_FreeValue(ctx, wid_v);
                        }
                    }
                    if (jsIsException(ctrl_v)) {
                        const exc = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc);
                    } else {
                        JS_FreeValue(ctx, ctrl_v);
                    }
                }
                if (jsIsException(swc_v)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                } else {
                    JS_FreeValue(ctx, swc_v);
                }
            }
            if (jsIsException(nav_v)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, nav_v);
            }
        }
    } else {
        let is_secure_ctx = true;
        if (init_val.tag == JS_TAG_OBJECT && !jsIsNull(init_val)) {
            const bsw_v = unsafe { JS_GetPropertyStr(ctx, init_val, "_bypassServiceWorker") };
            if (jsIsException(bsw_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (jsToBool(ctx, bsw_v)) is_secure_ctx = false;
                JS_FreeValue(ctx, bsw_v);
            }
        }
        if (is_secure_ctx) {
            const sc_v = unsafe { JS_GetPropertyStr(ctx, ctrl_win, "isSecureContext") };
            if (jsIsException(sc_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (!jsIsUndefined(sc_v) && !jsIsNull(sc_v) && !jsToBool(ctx, sc_v)) is_secure_ctx = false;
                JS_FreeValue(ctx, sc_v);
            }
        }
        if (is_secure_ctx) {
            const find_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_find_controller_for_url") };
            if (JS_IsFunction(ctx, find_fn)) {
                let fargs: [1]JSValue = [jsNewString(ctx, url_s)];
                const res = JS_Call(ctx, find_fn, global, 1, unsafe { @ptrCast(&fargs[0]) });
                JS_FreeValue(ctx, fargs[0]);
                if (jsIsException(res)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                    JS_FreeValue(ctx, res);
                } else {
                    let wid_f: f64 = 0.0;
                    if (JS_ToFloat64(ctx, &wid_f, res) == 0 && wid_f > 0.0) {
                        sw_wid = @as(i32, @intFromFloat(wid_f));
                    }
                    JS_FreeValue(ctx, res);
                }
            } else if (jsIsException(find_fn)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
            JS_FreeValue(ctx, find_fn);
        }
    }

    return fcExecuteHttpFetch(
        ctx,
        req_obj,
        sig_val,
        url_s,
        method_s,
        mode_s,
        cred_s,
        redir_s,
        rp_s,
        ref_s,
        loc_info.href,
        loc_info.origin,
        cache_s,
        body_bytes,
        mime_s,
        &req_headers,
        is_navigation,
        is_reload_navigation,
        is_history_navigation,
        initiator_type,
        sw_wid,
        ctrl_win,
        on_network_upload_v,
        allow_url_credentials,
    );
}

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------

pub fn registerFetchCore(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    * = headersGetClassId();
    * = requestGetClassId();
    * = responseGetClassId();

    if (g_fetch_state_class_id == 0) * = JS_NewClassID(rt, &g_fetch_state_class_id);
    let state_def = JSClassDef{
        class_name: "FetchAsyncState",
        finalizer: qjs_fetch_state_finalizer,
        gc_mark: qjs_fetch_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_fetch_state_class_id, &state_def);
    const proto = JS_NewObject(ctx);
    JS_SetClassProto(ctx, g_fetch_state_class_id, proto);

    webidlDefineMethod(ctx, global_obj, "fetch", qjs_fetch, 1);
    const fetch_fn = unsafe { JS_NewCFunction2(ctx, qjs_fetch, "fetch", 1, 0, 0) };
    * = unsafe { JS_SetPropertyStr(ctx, global_obj, "__capsurf_native_fetch", fetch_fn) };
}
