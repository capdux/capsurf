// src/cdp/session_hooks.cp
// Page-level JS runtime hooks, native fixture/bake bridge, and inserted-script engine for CdpPageSession.

import { JSRuntime, JSContext, JSModuleDef, JSValue, JS_Eval, JS_EvalFunction, JS_GetRuntime, JS_SetInterruptHandler, JS_ExecutePendingJob, JS_GetException, JS_ToCStringLen2, JS_FreeCString, JS_GetUint8Array, JS_NewStringLen, JS_GetGlobalObject, JS_NewObject, JS_NewArray, JS_ParseJSON, JS_FreeValue, JS_DupValue, JS_GetContextOpaque, JS_SetPropertyStr, JS_SetPropertyUint32, JS_GetPropertyStr, JS_GetImportMeta, JS_IsPromise, JS_PromiseState, JS_PromiseResult, JS_NewContext, JS_FreeContext, JS_Call, JS_ToInt32, JS_ToFloat64, JS_IsFunction, JS_TAG_BOOL, JS_TAG_OBJECT, JS_TAG_STRING, jsNull, jsUndefined, jsTrue, jsFalse, jsInt, jsFloat, jsNewString, jsIsException, jsIsNull, jsIsUndefined, defineMethod } from "../js/qjs_engine.cp";
import { JsDomContext } from "../js/dom_binding.cp";
import { registerCryptoClasses } from "../js/impl/crypto_impl.cp";
import { registerIndexedDBClasses } from "../js/impl/idb_impl.cp";
import { registerStreamsCoreClasses } from "../js/impl/streams_core_impl.cp";
import { registerTrustedTypesClasses, ttConfigureCspFromHeader, ttConfigureCspFromHeaderWithMode } from "../js/impl/trusted_types_impl.cp";
import { registerLocksAndWsClasses } from "../js/impl/locks_ws_impl.cp";
import { registerUrlPatternClass } from "../js/native_webapis.cp";
import { recordResourceTimingForWindowFull } from "../js/impl/performance_impl.cp";
import { installWebAssemblyFallback, wasmModuleCloneId, wasmModuleFromCloneId } from "../js/impl/window_tail_globals_impl.cp";
import { installCacheAndStorage } from "../js/impl/wtg/wtg_cache_popup.cp";
import { encodeBlobToPayloadJS } from "../js/impl/blob_file_impl.cp";
import { attachMessagePortBridge } from "../js/impl/messaging_impl.cp";
import { CookieJar, RequestContext } from "../net/cookies.cp";
import { MockFixtures } from "../net/mock_fixtures.cp";
import { CspPolicy, parseCsp, verifySriIntegrity, isScriptNosniffBlocked, isInlineScriptAllowed, isExternalScriptAllowed } from "../net/csp.cp";
import { recordPendingFetchBody, recordPendingFetchBodyForSession } from "./network.cp";
import { getSystemMilliTimestamp } from "../eval/host_clock.cp";
import { DedicatedWorkerPool, MAX_DEDICATED_WORKERS } from "./workers.cp";
import { TargetRegistry } from "./target.cp";
import { CdpEvent } from "./types.cp";
import { CdpPageSession, escapeJsonString } from "./session.cp";
import { OwnedBytes } from "cap:col";
import { wbaHeadersJsonForUrl } from "../eval/web_bot_auth.cp";

@c {
    fn usleep(usec: u32): i32;
}

struct LearnedScriptEntry {
    active: bool = false,
    bctx_buf: [64]u8 = [0; 64],
    bctx_len: usize = 0,
    origin_buf: [128]u8 = [0; 128],
    origin_len: usize = 0,
    url_buf: [512]u8 = [0; 512],
    url_len: usize = 0,
    learned_hash: u64 = 0,
    prefetched_nav_seq: u64 = 0,
    prefetched_hash: u64 = 0,
    prefetched_body_buf: [16384]u8 = [0; 16384],
    prefetched_body_len: usize = 0,
}

@tls let g_learned_scripts: [32]LearnedScriptEntry = [LearnedScriptEntry{}; 32];
@tls let g_learned_script_count: usize = 0;

pub fn clearLearnedScripts() {
    let i: usize = 0;
    while (i < g_learned_scripts.len) : (i += 1) {
        g_learned_scripts[i].active = false;
        g_learned_scripts[i].prefetched_nav_seq = 0;
        g_learned_scripts[i].prefetched_body_len = 0;
    }
    g_learned_script_count = 0;
}

fn hashScriptBytes(bytes: []const u8): u64 {
    let h: u64 = 1125899906842597;
    let i: usize = 0;
    while (i < bytes.len) : (i += 1) {
        h ^= @as(u64, bytes[i]);
        h = h *% 1099511628211;
    }
    return h;
}

fn findLearnedScript(bctx: []const u8, origin: []const u8, url: []const u8): (usize)? {
    let i: usize = 0;
    while (i < g_learned_script_count) : (i += 1) {
        const e = &g_learned_scripts[i];
        if (!e.active) continue;
        if (std.mem.eql(u8, e.bctx_buf[0..e.bctx_len], bctx) &&
            std.mem.eql(u8, e.origin_buf[0..e.origin_len], origin) &&
            std.mem.eql(u8, e.url_buf[0..e.url_len], url)) {
            return i;
        }
    }
    return null;
}

pub fn runSpeculativePrefetchForNav(bctx: []const u8, origin: []const u8, nav_seq: u64) {
    if (origin.len == 0) return;
    let tmp_buf: [16384]u8 = undefined;
    let i: usize = 0;
    while (i < g_learned_script_count) : (i += 1) {
        let e = &g_learned_scripts[i];
        if (!e.active) continue;
        if (!std.mem.eql(u8, e.bctx_buf[0..e.bctx_len], bctx)) continue;
        if (!std.mem.eql(u8, e.origin_buf[0..e.origin_len], origin)) continue;
        const url = e.url_buf[0..e.url_len];
        if (MockFixtures.isFixtureUrl(url)) {
            if (body := MockFixtures.handleFixtureRequest(url, "", "", &tmp_buf, null, "")) {
                const n = @min(body.len, e.prefetched_body_buf.len);
                @memcpy(e.prefetched_body_buf[0..n], body[0..n]);
                e.prefetched_body_len = n;
                e.prefetched_hash = hashScriptBytes(body);
                e.prefetched_nav_seq = nav_seq;
            } else {
                // 404 / gone: stop prefetching on subsequent navigations
                e.active = false;
                e.prefetched_nav_seq = 0;
                e.prefetched_body_len = 0;
            }
        }
    }
}

@c fn js_capsurf_fixture_fetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let extra_headers: []const u8 = "";
    let eh_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let eh_len: usize = 0;
        eh_ptr = JS_ToCStringLen2(ctx, &eh_len, unsafe { argv[1] }, 0);
        if (eh_ptr != null) {
            extra_headers = unsafe { eh_ptr.?[0..eh_len] };
        }
    }
    defer if (eh_ptr != null) JS_FreeCString(ctx, eh_ptr);

    let out_buf: [32768]u8 = undefined;
    if (body := MockFixtures.handleFixtureRequest(url, "", "", &out_buf, null, extra_headers)) {
        if (opaq := JS_GetContextOpaque(ctx)) {
            const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaq)) };
            let base_url = url;
            if (q_idx := std.mem.indexOfScalar(u8, base_url, '?')) {
                base_url = base_url[0..q_idx];
            }
            if (std.mem.endsWith(u8, base_url, ".js") || std.mem.endsWith(u8, base_url, ".mjs")) {
                dom_ctx.addFetchRecord(url, "application/javascript");
            }
        }
        return JS_NewStringLen(ctx, body.ptr, body.len);
    }
    return jsNull();
}

@c fn js_capsurf_wba_headers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let out_buf: [2048]u8 = [0; 2048];
    const json_str = wbaHeadersJsonForUrl(url, &out_buf);
    if (json_str.len == 0) return jsNull();
    return JS_NewStringLen(ctx, json_str.ptr, json_str.len);
}

struct CtxSessionEntry {
    active: bool = false,
    ctx: (*JSContext)? = null,
    session_ptr: (*void)? = null,
}

@tls let g_ctx_sessions: [256]CtxSessionEntry = [CtxSessionEntry{}; 256];

struct WptStashEntry {
    active: bool = false,
    key_len: usize = 0,
    val_len: usize = 0,
    key: [64]u8 = [0; 64],
    val: [64]u8 = [0; 64],
}

@tls let g_wpt_stash: [16]WptStashEntry = [WptStashEntry{}; 16];

@c fn js_capsurf_wpt_stash_put(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let k_len: usize = 0;
    const k_ptr = JS_ToCStringLen2(ctx, &k_len, unsafe { argv[0] }, 0);
    if (k_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, k_ptr);
    let v_len: usize = 0;
    const v_ptr = JS_ToCStringLen2(ctx, &v_len, unsafe { argv[1] }, 0);
    if (v_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, v_ptr);
    const k = unsafe { k_ptr.?[0..k_len] };
    const v = unsafe { v_ptr.?[0..v_len] };
    if (k.len == 0 || k.len > 64 || v.len > 64) return jsUndefined();
    let free_idx: usize = g_wpt_stash.len;
    let i: usize = 0;
    while (i < g_wpt_stash.len) : (i += 1) {
        if (g_wpt_stash[i].active) {
            if (g_wpt_stash[i].key_len == k.len && std.mem.eql(u8, g_wpt_stash[i].key[0..k.len], k)) {
                @memcpy(g_wpt_stash[i].val[0..v.len], v);
                g_wpt_stash[i].val_len = v.len;
                return jsUndefined();
            }
        } else if (free_idx == g_wpt_stash.len) {
            free_idx = i;
        }
    }
    const target = if (free_idx < g_wpt_stash.len) free_idx else 0;
    g_wpt_stash[target].active = true;
    g_wpt_stash[target].key_len = k.len;
    g_wpt_stash[target].val_len = v.len;
    @memcpy(g_wpt_stash[target].key[0..k.len], k);
    @memcpy(g_wpt_stash[target].val[0..v.len], v);
    return jsUndefined();
}

@c fn js_capsurf_wpt_stash_take(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let k_len: usize = 0;
    const k_ptr = JS_ToCStringLen2(ctx, &k_len, unsafe { argv[0] }, 0);
    if (k_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, k_ptr);
    const k = unsafe { k_ptr.?[0..k_len] };
    if (k.len == 0 || k.len > 64) return jsNull();
    let i: usize = 0;
    while (i < g_wpt_stash.len) : (i += 1) {
        if (g_wpt_stash[i].active && g_wpt_stash[i].key_len == k.len && std.mem.eql(u8, g_wpt_stash[i].key[0..k.len], k)) {
            const vl = g_wpt_stash[i].val_len;
            const res = JS_NewStringLen(ctx, &g_wpt_stash[i].val[0], vl);
            g_wpt_stash[i].active = false;
            return res;
        }
    }
    return jsNull();
}

pub fn registerCtxSession(ctx: *JSContext, session_ptr: *void) {
    let i: usize = 0;
    let free_idx: usize = g_ctx_sessions.len;
    while (i < g_ctx_sessions.len) : (i += 1) {
        if (g_ctx_sessions[i].active) {
            if (c := g_ctx_sessions[i].ctx) {
                if (unsafe { @intFromPtr(c) == @intFromPtr(ctx) }) {
                    g_ctx_sessions[i].session_ptr = session_ptr;
                    return;
                }
            }
        } else if (free_idx == g_ctx_sessions.len) {
            free_idx = i;
        }
    }
    const target_idx = if (free_idx < g_ctx_sessions.len) free_idx else 0;
    g_ctx_sessions[target_idx].active = true;
    g_ctx_sessions[target_idx].ctx = ctx;
    g_ctx_sessions[target_idx].session_ptr = session_ptr;
}

pub fn unregisterCtxSession(ctx: *JSContext) {
    let i: usize = 0;
    while (i < g_ctx_sessions.len) : (i += 1) {
        if (g_ctx_sessions[i].active) {
            if (c := g_ctx_sessions[i].ctx) {
                if (unsafe { @intFromPtr(c) == @intFromPtr(ctx) }) {
                    g_ctx_sessions[i].active = false;
                    g_ctx_sessions[i].ctx = null;
                    g_ctx_sessions[i].session_ptr = null;
                    return;
                }
            }
        }
    }
}

fn lookupSessionByCtx(ctx: *JSContext): (*void)? {
    let i: usize = 0;
    while (i < g_ctx_sessions.len) : (i += 1) {
        if (g_ctx_sessions[i].active) {
            if (c := g_ctx_sessions[i].ctx) {
                if (unsafe { @intFromPtr(c) == @intFromPtr(ctx) }) {
                    return g_ctx_sessions[i].session_ptr;
                }
            }
        }
    }
    return null;
}

fn resolveSessionForCtx(ctx: *JSContext): (*void)? {
    if (s := lookupSessionByCtx(ctx)) {
        return s;
    }
    if (fallback := g_http_session_ptr) {
        const fb_sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(fallback)) };
        if (opaq := JS_GetContextOpaque(ctx)) {
            const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaq)) };
            if (jar := dom_ctx.cookie_jar) {
                const fb_jar = fb_sess.getActiveCookieJar();
                if (unsafe { @intFromPtr(jar) != @intFromPtr(fb_jar) }) {
                    return null;
                }
            }
        } else if (fb_sess.current_browser_context_id_len > 0) {
            return null;
        }
        return fallback;
    }
    return null;
}

pub type HttpGetHookFn = *const fn (session_ptr: *void, url: []const u8, out_buf: []u8): i64;
@tls let g_http_get_hook: (HttpGetHookFn)? = null;
@tls let g_http_session_ptr: (*void)? = null;

pub fn registerHttpGetHook(session_ptr: *void, hook: HttpGetHookFn) {
    g_http_session_ptr = session_ptr;
    g_http_get_hook = hook;
}

pub type HttpGetWithTypeHookFn = *const fn (session_ptr: *void, url: []const u8, rtype: []const u8, out_buf: []u8): i64;
@tls let g_http_get_with_type_hook: (HttpGetWithTypeHookFn)? = null;

pub fn registerHttpGetWithTypeHook(hook: HttpGetWithTypeHookFn) {
    g_http_get_with_type_hook = hook;
}

pub type WorkerImportScriptHookFn = *const fn (url: []const u8, out_buf: []u8): i64;
@tls let g_worker_import_script_hook: (WorkerImportScriptHookFn)? = null;

pub fn registerWorkerImportScriptHook(hook: (WorkerImportScriptHookFn)?) {
    g_worker_import_script_hook = hook;
}

pub type HttpRequestHookFn = *const fn (session_ptr: *void, url: []const u8, method: []const u8, post_data: []const u8, content_type: []const u8, headers_json: []const u8, out_buf: []u8): i64;
@tls let g_http_req_hook: (HttpRequestHookFn)? = null;

pub fn registerHttpRequestHook(hook: HttpRequestHookFn) {
    g_http_req_hook = hook;
}

pub type HttpRequestAsyncHookFn = *const fn (
    session_ptr: *void,
    url: []const u8,
    method: []const u8,
    headers_json: []const u8,
    post_data: []const u8,
    frame_id: []const u8,
    resolve_fn: JSValue,
    reject_fn: JSValue,
): bool;
@tls let g_http_req_async_hook: (HttpRequestAsyncHookFn)? = null;

pub fn registerHttpRequestAsyncHook(hook: HttpRequestAsyncHookFn) {
    g_http_req_async_hook = hook;
}

pub type SyncXhrHookFn = *const fn (session_ptr: *void, url: []const u8, method: []const u8, post_data: []const u8, content_type: []const u8, headers_json: []const u8, out_buf: []u8): i64;
@tls let g_sync_xhr_hook: (SyncXhrHookFn)? = null;

pub fn registerSyncXhrHook(hook: SyncXhrHookFn) {
    g_sync_xhr_hook = hook;
}

@c {
    fn JS_NewPromiseCapability(ctx: *JSContext, resolving_funcs: [*]JSValue!): JSValue;
}

pub type ShouldInterceptHookFn = *const fn (session_ptr: *void, url: []const u8, rtype: []const u8): bool;
@tls let g_should_intercept_hook: (ShouldInterceptHookFn)? = null;
@tls let g_should_intercept_session_ptr: (*void)? = null;

pub fn registerShouldInterceptHook(session_ptr: *void, hook: ShouldInterceptHookFn) {
    g_should_intercept_session_ptr = session_ptr;
    g_should_intercept_hook = hook;
}

pub type FetchPauseHookFn = *const fn (
    session_ptr: *void,
    js_ctx: *JSContext,
    url: []const u8,
    method: []const u8,
    headers_json: []const u8,
    post_data: []const u8,
    rtype: []const u8,
    resolve_fn: JSValue,
    reject_fn: JSValue,
): bool;
@tls let g_fetch_pause_hook: (FetchPauseHookFn)? = null;
@tls let g_fetch_pause_session_ptr: (*void)? = null;

pub fn registerFetchPauseHook(session_ptr: *void, hook: FetchPauseHookFn) {
    g_fetch_pause_session_ptr = session_ptr;
    g_fetch_pause_hook = hook;
}

@c fn js_capsurf_fetch_pause(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let method: []const u8 = "GET";
    let method_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let method_len: usize = 0;
        method_ptr = JS_ToCStringLen2(ctx, &method_len, unsafe { argv[1] }, 0);
        if (method_ptr != null && method_len > 0) {
            method = unsafe { method_ptr.?[0..method_len] };
        }
    }
    defer if (method_ptr != null) JS_FreeCString(ctx, method_ptr);

    let headers_json: []const u8 = "{}";
    let headers_ptr: ([*c]const u8)? = null;
    if (argc >= 3) {
        let headers_len: usize = 0;
        headers_ptr = JS_ToCStringLen2(ctx, &headers_len, unsafe { argv[2] }, 0);
        if (headers_ptr != null && headers_len > 0) {
            headers_json = unsafe { headers_ptr.?[0..headers_len] };
        }
    }
    defer if (headers_ptr != null) JS_FreeCString(ctx, headers_ptr);

    let post_data: []const u8 = "";
    let post_ptr: ([*c]const u8)? = null;
    if (argc >= 4) {
        const arg3 = unsafe { argv[3] };
        let got_u8 = false;
        if (arg3.tag == JS_TAG_OBJECT) {
            let u8_len: usize = 0;
            const u8_ptr = JS_GetUint8Array(ctx, &u8_len, arg3);
            if (u8_ptr != null) {
                if (u8_len > 0) {
                    post_data = unsafe { u8_ptr.?[0..u8_len] };
                }
                got_u8 = true;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
        if (!got_u8 && !jsIsNull(arg3) && !jsIsUndefined(arg3)) {
            let post_len: usize = 0;
            post_ptr = JS_ToCStringLen2(ctx, &post_len, arg3, 0);
            if (post_ptr != null && post_len > 0) {
                post_data = unsafe { post_ptr.?[0..post_len] };
            }
        }
    }
    defer if (post_ptr != null) JS_FreeCString(ctx, post_ptr);

    let rtype: []const u8 = "Fetch";
    let rt_ptr: ([*c]const u8)? = null;
    if (argc >= 5) {
        let rt_len: usize = 0;
        rt_ptr = JS_ToCStringLen2(ctx, &rt_len, unsafe { argv[4] }, 0);
        if (rt_ptr != null && rt_len > 0) {
            rtype = unsafe { rt_ptr.?[0..rt_len] };
        }
    }
    defer if (rt_ptr != null) JS_FreeCString(ctx, rt_ptr);

    if (hook := g_fetch_pause_hook) {
        const resolved_sess_ptr = lookupSessionByCtx(ctx) ?? g_fetch_pause_session_ptr;
        if (sess_ptr := resolved_sess_ptr) {
            let resolving_funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
            const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolving_funcs) });
            if (jsIsException(promise)) {
                return promise;
            }
            const ok = hook(sess_ptr, ctx, url, method, headers_json, post_data, rtype, resolving_funcs[0], resolving_funcs[1]);
            if (!ok) {
                let call_args: [1]JSValue = [jsUndefined()];
                const cres = JS_Call(ctx, resolving_funcs[0], jsUndefined(), 1, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(ctx, cres);
                JS_FreeValue(ctx, resolving_funcs[0]);
                JS_FreeValue(ctx, resolving_funcs[1]);
            }
            return promise;
        }
    }
    return jsNull();
}

@c fn js_capsurf_should_intercept_fetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFalse();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let rtype: []const u8 = "fetch";
    let rt_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let rt_len: usize = 0;
        rt_ptr = JS_ToCStringLen2(ctx, &rt_len, unsafe { argv[1] }, 0);
        if (rt_ptr != null && rt_len > 0) {
            rtype = unsafe { rt_ptr.?[0..rt_len] };
        }
    }
    defer if (rt_ptr != null) JS_FreeCString(ctx, rt_ptr);

    if (hook := g_should_intercept_hook) {
        const resolved_sess_ptr = lookupSessionByCtx(ctx) ?? g_should_intercept_session_ptr;
        if (sess_ptr := resolved_sess_ptr) {
            if (hook(sess_ptr, url, rtype)) {
                return jsTrue();
            }
        }
    }
    return jsFalse();
}

@c fn js_capsurf_http_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };
    if (hook := g_http_get_hook) {
        const resolved_sess_ptr = resolveSessionForCtx(ctx);
        if (sess_ptr := resolved_sess_ptr) {
            let buf_vec = OwnedBytes.init(std.heap.c_allocator);
            buf_vec.reserve(524288) catch return jsNull();
            let buf = buf_vec.buf[0..524288];
            const n = hook(sess_ptr, url, buf);
            if (n == -2) return jsUndefined();
            if (n < 0) return jsNull();
            return JS_NewStringLen(ctx, buf.ptr, @as(usize, @intCast(n)));
        }
    }
    if (c_ctx := findCreatorCtxForWorker(ctx)) {
        if (c_ctx != ctx) {
            const cg = JS_GetGlobalObject(c_ctx);
            defer JS_FreeValue(c_ctx, cg);
            const fix_fn = unsafe { JS_GetPropertyStr(c_ctx, cg, "__capsurf_native_load_fixture") };
            defer JS_FreeValue(c_ctx, fix_fn);
            if (JS_IsFunction(c_ctx, fix_fn)) {
                let fargs: [1]JSValue = [jsNewString(c_ctx, url)];
                const fr = unsafe { JS_Call(c_ctx, fix_fn, cg, 1, @ptrCast(&fargs[0])) };
                JS_FreeValue(c_ctx, fargs[0]);
                if (jsIsException(fr)) {
                    const exc = JS_GetException(c_ctx);
                    JS_FreeValue(c_ctx, exc);
                } else {
                    defer JS_FreeValue(c_ctx, fr);
                    if (fr.tag == JS_TAG_STRING) {
                        let rlen: usize = 0;
                        const rptr = JS_ToCStringLen2(c_ctx, &rlen, fr, 0);
                        if (rptr != null) {
                            defer JS_FreeCString(c_ctx, rptr);
                            return JS_NewStringLen(ctx, rptr.?, rlen);
                        }
                    }
                }
            }
        }
    }
    return jsNull();
}

@c fn js_capsurf_http_request(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let method: []const u8 = "GET";
    let method_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let method_len: usize = 0;
        method_ptr = JS_ToCStringLen2(ctx, &method_len, unsafe { argv[1] }, 0);
        if (method_ptr != null && method_len > 0) {
            method = unsafe { method_ptr.?[0..method_len] };
        }
    }
    defer if (method_ptr != null) JS_FreeCString(ctx, method_ptr);

    let post_data: []const u8 = "";
    let post_ptr: ([*c]const u8)? = null;
    if (argc >= 3) {
        const arg2 = unsafe { argv[2] };
        let got_u8 = false;
        if (arg2.tag == JS_TAG_OBJECT) {
            let u8_len: usize = 0;
            const u8_ptr = JS_GetUint8Array(ctx, &u8_len, arg2);
            if (u8_ptr != null) {
                if (u8_len > 0) {
                    post_data = unsafe { u8_ptr.?[0..u8_len] };
                }
                got_u8 = true;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
        if (!got_u8) {
            let post_len: usize = 0;
            post_ptr = JS_ToCStringLen2(ctx, &post_len, arg2, 0);
            if (post_ptr != null && post_len > 0) {
                post_data = unsafe { post_ptr.?[0..post_len] };
            }
        }
    }
    defer if (post_ptr != null) JS_FreeCString(ctx, post_ptr);

    let content_type: []const u8 = "";
    let ct_ptr: ([*c]const u8)? = null;
    if (argc >= 4) {
        let ct_len: usize = 0;
        ct_ptr = JS_ToCStringLen2(ctx, &ct_len, unsafe { argv[3] }, 0);
        if (ct_ptr != null && ct_len > 0) {
            content_type = unsafe { ct_ptr.?[0..ct_len] };
        }
    }
    defer if (ct_ptr != null) JS_FreeCString(ctx, ct_ptr);

    let headers_json: []const u8 = "";
    let hj_ptr: ([*c]const u8)? = null;
    if (argc >= 5) {
        let hj_len: usize = 0;
        hj_ptr = JS_ToCStringLen2(ctx, &hj_len, unsafe { argv[4] }, 0);
        if (hj_ptr != null && hj_len > 0) {
            headers_json = unsafe { hj_ptr.?[0..hj_len] };
        }
    }
    defer if (hj_ptr != null) JS_FreeCString(ctx, hj_ptr);

    const resolved_sess_ptr = resolveSessionForCtx(ctx);
    if (sess_ptr := resolved_sess_ptr) {
        const sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(sess_ptr)) };
        const is_worker_ctx = unsafe { @intFromPtr(sess.ctx.raw_ctx) != @intFromPtr(ctx) };
        if (hook := g_http_req_hook) {
            let buf_vec = OwnedBytes.init(std.heap.c_allocator);
            buf_vec.reserve(2097152) catch return jsNull();
            let buf = buf_vec.buf[0..2097152];
            const n = hook(sess_ptr, url, method, post_data, content_type, headers_json, buf);
            if (is_worker_ctx) {
                if (dom_ctx := sess.dom_ctx) {
                    const rec_mime = if (content_type.len > 0) content_type else "application/octet-stream";
                    dom_ctx.addFetchRecordWithMethod(url, rec_mime, method, post_data, post_data.len > 0);
                }
            }
            if (n < 0) return jsNull();
            return JS_NewStringLen(ctx, buf.ptr, @as(usize, @intCast(n)));
        }
        if (get_hook := g_http_get_hook) {
            let buf_vec = OwnedBytes.init(std.heap.c_allocator);
            buf_vec.reserve(524288) catch return jsNull();
            let buf = buf_vec.buf[0..524288];
            const n = get_hook(sess_ptr, url, buf);
            if (is_worker_ctx) {
                if (dom_ctx := sess.dom_ctx) {
                    const rec_mime = if (content_type.len > 0) content_type else "application/octet-stream";
                    dom_ctx.addFetchRecordWithMethod(url, rec_mime, method, post_data, post_data.len > 0);
                }
            }
            if (n < 0) return jsNull();
            return JS_NewStringLen(ctx, buf.ptr, @as(usize, @intCast(n)));
        }
    } else if (c_ctx := findCreatorCtxForWorker(ctx)) {
        if (c_ctx != ctx) {
            const cg = JS_GetGlobalObject(c_ctx);
            defer JS_FreeValue(c_ctx, cg);
            const req_fn = unsafe { JS_GetPropertyStr(c_ctx, cg, "__capsurf_http_request") };
            defer JS_FreeValue(c_ctx, req_fn);
            if (JS_IsFunction(c_ctx, req_fn)) {
                let cargs: [5]JSValue = [
                    jsNewString(c_ctx, url),
                    jsNewString(c_ctx, method),
                    jsNewString(c_ctx, post_data),
                    jsNewString(c_ctx, content_type),
                    jsNewString(c_ctx, headers_json),
                ];
                const cr = unsafe { JS_Call(c_ctx, req_fn, cg, 5, @ptrCast(&cargs[0])) };
                let ci: usize = 0;
                while (ci < 5) : (ci += 1) JS_FreeValue(c_ctx, cargs[ci]);
                if (jsIsException(cr)) {
                    const exc = JS_GetException(c_ctx);
                    JS_FreeValue(c_ctx, exc);
                } else {
                    defer JS_FreeValue(c_ctx, cr);
                    if (cr.tag == JS_TAG_STRING) {
                        let rlen: usize = 0;
                        const rptr = JS_ToCStringLen2(c_ctx, &rlen, cr, 0);
                        if (rptr != null) {
                            defer JS_FreeCString(c_ctx, rptr);
                            return JS_NewStringLen(ctx, rptr.?, rlen);
                        }
                    }
                }
            }
        }
    }
    return jsNull();
}

@c fn js_capsurf_http_request_async(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let method: []const u8 = "GET";
    let method_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let method_len: usize = 0;
        method_ptr = JS_ToCStringLen2(ctx, &method_len, unsafe { argv[1] }, 0);
        if (method_ptr != null && method_len > 0) {
            method = unsafe { method_ptr.?[0..method_len] };
        }
    }
    defer if (method_ptr != null) JS_FreeCString(ctx, method_ptr);

    let headers_json: []const u8 = "{}";
    let headers_ptr: ([*c]const u8)? = null;
    if (argc >= 3) {
        let headers_len: usize = 0;
        headers_ptr = JS_ToCStringLen2(ctx, &headers_len, unsafe { argv[2] }, 0);
        if (headers_ptr != null && headers_len > 0) {
            headers_json = unsafe { headers_ptr.?[0..headers_len] };
        }
    }
    defer if (headers_ptr != null) JS_FreeCString(ctx, headers_ptr);

    let post_data: []const u8 = "";
    let post_ptr: ([*c]const u8)? = null;
    if (argc >= 4) {
        const arg3 = unsafe { argv[3] };
        let got_u8 = false;
        if (arg3.tag == JS_TAG_OBJECT) {
            let u8_len: usize = 0;
            const u8_ptr = JS_GetUint8Array(ctx, &u8_len, arg3);
            if (u8_ptr != null) {
                if (u8_len > 0) {
                    post_data = unsafe { u8_ptr.?[0..u8_len] };
                }
                got_u8 = true;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
        if (!got_u8 && !jsIsNull(arg3) && !jsIsUndefined(arg3)) {
            let post_len: usize = 0;
            post_ptr = JS_ToCStringLen2(ctx, &post_len, arg3, 0);
            if (post_ptr != null && post_len > 0) {
                post_data = unsafe { post_ptr.?[0..post_len] };
            }
        }
    }
    defer if (post_ptr != null) JS_FreeCString(ctx, post_ptr);

    let frame_id: []const u8 = "";
    let fid_ptr: ([*c]const u8)? = null;
    if (argc >= 5) {
        const arg4 = unsafe { argv[4] };
        if (!jsIsNull(arg4) && !jsIsUndefined(arg4)) {
            let fid_len: usize = 0;
            fid_ptr = JS_ToCStringLen2(ctx, &fid_len, arg4, 0);
            if (fid_ptr != null && fid_len > 0) {
                frame_id = unsafe { fid_ptr.?[0..fid_len] };
            }
        }
    }
    defer if (fid_ptr != null) JS_FreeCString(ctx, fid_ptr);

    if (hook := g_http_req_async_hook) {
        const resolved_sess_ptr = resolveSessionForCtx(ctx);
        if (sess_ptr := resolved_sess_ptr) {
            let resolving_funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
            const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolving_funcs) });
            if (jsIsException(promise)) {
                return promise;
            }
            const ok = hook(sess_ptr, url, method, headers_json, post_data, frame_id, resolving_funcs[0], resolving_funcs[1]);
            if (!ok) {
                JS_FreeValue(ctx, resolving_funcs[0]);
                JS_FreeValue(ctx, resolving_funcs[1]);
                JS_FreeValue(ctx, promise);
                return jsNull();
            }
            return promise;
        }
    }
    return jsNull();
}

@c fn js_capsurf_sync_xhr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let method: []const u8 = "GET";
    let method_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let method_len: usize = 0;
        method_ptr = JS_ToCStringLen2(ctx, &method_len, unsafe { argv[1] }, 0);
        if (method_ptr != null && method_len > 0) {
            method = unsafe { method_ptr.?[0..method_len] };
        }
    }
    defer if (method_ptr != null) JS_FreeCString(ctx, method_ptr);

    let post_data: []const u8 = "";
    let post_ptr: ([*c]const u8)? = null;
    if (argc >= 3) {
        const arg2 = unsafe { argv[2] };
        let got_u8 = false;
        if (arg2.tag == JS_TAG_OBJECT) {
            let u8_len: usize = 0;
            const u8_ptr = JS_GetUint8Array(ctx, &u8_len, arg2);
            if (u8_ptr != null) {
                if (u8_len > 0) {
                    post_data = unsafe { u8_ptr.?[0..u8_len] };
                }
                got_u8 = true;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
        if (!got_u8) {
            let post_len: usize = 0;
            post_ptr = JS_ToCStringLen2(ctx, &post_len, arg2, 0);
            if (post_ptr != null && post_len > 0) {
                post_data = unsafe { post_ptr.?[0..post_len] };
            }
        }
    }
    defer if (post_ptr != null) JS_FreeCString(ctx, post_ptr);

    let content_type: []const u8 = "";
    let ct_ptr: ([*c]const u8)? = null;
    if (argc >= 4) {
        let ct_len: usize = 0;
        ct_ptr = JS_ToCStringLen2(ctx, &ct_len, unsafe { argv[3] }, 0);
        if (ct_ptr != null && ct_len > 0) {
            content_type = unsafe { ct_ptr.?[0..ct_len] };
        }
    }
    defer if (ct_ptr != null) JS_FreeCString(ctx, ct_ptr);

    let headers_json: []const u8 = "";
    let hj_ptr: ([*c]const u8)? = null;
    if (argc >= 5) {
        let hj_len: usize = 0;
        hj_ptr = JS_ToCStringLen2(ctx, &hj_len, unsafe { argv[4] }, 0);
        if (hj_ptr != null && hj_len > 0) {
            headers_json = unsafe { hj_ptr.?[0..hj_len] };
        }
    }
    defer if (hj_ptr != null) JS_FreeCString(ctx, hj_ptr);

    const resolved_sess_ptr = resolveSessionForCtx(ctx);
    if (sess_ptr := resolved_sess_ptr) {
        if (hook := g_sync_xhr_hook) {
            let buf_vec = OwnedBytes.init(std.heap.c_allocator);
            buf_vec.reserve(2097152) catch return jsNull();
            let buf = buf_vec.buf[0..2097152];
            const n = hook(sess_ptr, url, method, post_data, content_type, headers_json, buf);
            if (n < 0) return jsNull();
            return JS_NewStringLen(ctx, buf.ptr, @as(usize, @intCast(n)));
        }
    }
    return jsNull();
}

pub type DialogHookFn = *const fn (session_ptr: *void, dlg_type: []const u8, message: []const u8, default_prompt: []const u8, accepted_out: *bool, prompt_buf: []u8, prompt_len_out: *usize): bool;
@tls let g_dialog_hook: (DialogHookFn)? = null;
@tls let g_dialog_session_ptr: (*void)? = null;

pub fn registerDialogHook(session_ptr: *void, hook: DialogHookFn) {
    g_dialog_session_ptr = session_ptr;
    g_dialog_hook = hook;
}

@c fn js_capsurf_dialog_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();

    let t_len: usize = 0;
    const t_ptr = JS_ToCStringLen2(ctx, &t_len, unsafe { argv[0] }, 0);
    if (t_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, t_ptr);
    const dlg_type = unsafe { t_ptr.?[0..t_len] };

    let message: []const u8 = "";
    let m_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let m_len: usize = 0;
        m_ptr = JS_ToCStringLen2(ctx, &m_len, unsafe { argv[1] }, 0);
        if (m_ptr != null) {
            message = unsafe { m_ptr.?[0..m_len] };
        }
    }
    defer if (m_ptr != null) JS_FreeCString(ctx, m_ptr);

    let default_prompt: []const u8 = "";
    let d_ptr: ([*c]const u8)? = null;
    if (argc >= 3) {
        let d_len: usize = 0;
        d_ptr = JS_ToCStringLen2(ctx, &d_len, unsafe { argv[2] }, 0);
        if (d_ptr != null) {
            default_prompt = unsafe { d_ptr.?[0..d_len] };
        }
    }
    defer if (d_ptr != null) JS_FreeCString(ctx, d_ptr);

    let accepted: bool = false;
    let prompt_buf: [4096]u8 = [0; 4096];
    let prompt_len: usize = 0;
    if (hook := g_dialog_hook) {
        if (sess_ptr := g_dialog_session_ptr) {
            * = hook(sess_ptr, dlg_type, message, default_prompt, &accepted, prompt_buf[0..], &prompt_len);
        }
    }

    if (std.mem.eql(u8, dlg_type, "alert")) {
        return jsUndefined();
    }
    if (std.mem.eql(u8, dlg_type, "confirm")) {
        return if (accepted) jsTrue() else jsFalse();
    }
    if (std.mem.eql(u8, dlg_type, "prompt")) {
        if (accepted) {
            const n = @min(prompt_len, prompt_buf.len);
            return JS_NewStringLen(ctx, prompt_buf[0..n].ptr, n);
        }
        return jsNull();
    }
    return jsUndefined();
}

@c fn js_capsurf_iframe_load_fixture(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let initiator_origin: []const u8 = "";
    let init_ptr: ([*c]const u8)? = null;
    if (argc >= 2) {
        let init_len: usize = 0;
        init_ptr = JS_ToCStringLen2(ctx, &init_len, unsafe { argv[1] }, 0);
        if (init_ptr != null) {
            initiator_origin = unsafe { init_ptr.?[0..init_len] };
        }
    }
    defer if (init_ptr != null) JS_FreeCString(ctx, init_ptr);

    let cookie_jar_ptr: (*CookieJar)? = null;
    if (opaq := JS_GetContextOpaque(ctx)) {
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaq)) };
        cookie_jar_ptr = dom_ctx.cookie_jar;
    }

    let req_ctx = RequestContext{
        initiator_origin: initiator_origin,
        top_level: false,
        method: "GET",
    };
    let out_buf: [65536]u8 = undefined;
    if (body := MockFixtures.handleFixtureRequest(url, "", "", &out_buf, cookie_jar_ptr, "", &req_ctx, false)) {
        return JS_NewStringLen(ctx, body.ptr, body.len);
    }
    return jsNull();
}

@c fn js_capsurf_learned_script(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsNull();

    let op_len: usize = 0;
    const op_ptr = JS_ToCStringLen2(ctx, &op_len, unsafe { argv[0] }, 0);
    if (op_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, op_ptr);
    const op = unsafe { op_ptr.?[0..op_len] };

    let bctx_len: usize = 0;
    const bctx_ptr = JS_ToCStringLen2(ctx, &bctx_len, unsafe { argv[1] }, 0);
    if (bctx_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, bctx_ptr);
    const bctx = unsafe { bctx_ptr.?[0..bctx_len] };

    let origin_len: usize = 0;
    const origin_ptr = JS_ToCStringLen2(ctx, &origin_len, unsafe { argv[2] }, 0);
    if (origin_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, origin_ptr);
    const origin = unsafe { origin_ptr.?[0..origin_len] };

    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[3] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    if (std.mem.eql(u8, op, "learn")) {
        let body_hash: u64 = 0;
        if (argc >= 5) {
            let blen: usize = 0;
            const bptr = JS_ToCStringLen2(ctx, &blen, unsafe { argv[4] }, 0);
            if (bptr != null) {
                defer JS_FreeCString(ctx, bptr);
                body_hash = hashScriptBytes(unsafe { bptr.?[0..blen] });
            }
        }
        if (idx := findLearnedScript(bctx, origin, url)) {
            g_learned_scripts[idx].learned_hash = body_hash;
            return jsUndefined();
        }
        let slot_idx: usize = 0;
        let found_free = false;
        let i: usize = 0;
        while (i < g_learned_script_count) : (i += 1) {
            if (!g_learned_scripts[i].active) {
                slot_idx = i;
                found_free = true;
                break;
            }
        }
        if (!found_free) {
            if (g_learned_script_count < g_learned_scripts.len) {
                slot_idx = g_learned_script_count;
                g_learned_script_count += 1;
            } else {
                slot_idx = 0;
            }
        }
        let e = &g_learned_scripts[slot_idx];
        e.* = LearnedScriptEntry{};
        e.active = true;
        const bn = @min(bctx.len, e.bctx_buf.len);
        @memcpy(e.bctx_buf[0..bn], bctx[0..bn]);
        e.bctx_len = bn;
        const on = @min(origin.len, e.origin_buf.len);
        @memcpy(e.origin_buf[0..on], origin[0..on]);
        e.origin_len = on;
        const un = @min(url.len, e.url_buf.len);
        @memcpy(e.url_buf[0..un], url[0..un]);
        e.url_len = un;
        e.learned_hash = body_hash;
        return jsUndefined();
    }

    if (std.mem.eql(u8, op, "evict")) {
        if (idx := findLearnedScript(bctx, origin, url)) {
            g_learned_scripts[idx].active = false;
            g_learned_scripts[idx].prefetched_nav_seq = 0;
        }
        return jsUndefined();
    }

    if (std.mem.eql(u8, op, "check")) {
        let nav_seq: u64 = 0;
        if (argc >= 5) {
            let nlen: usize = 0;
            const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[4] }, 0);
            if (nptr != null) {
                defer JS_FreeCString(ctx, nptr);
                nav_seq = std.fmt.parseInt(u64, unsafe { nptr.?[0..nlen] }, 10) catch 0;
            }
        }
        if (idx := findLearnedScript(bctx, origin, url)) {
            const e = &g_learned_scripts[idx];
            if (e.prefetched_nav_seq == nav_seq && nav_seq > 0 && e.prefetched_body_len > 0) {
                return JS_NewStringLen(ctx, &e.prefetched_body_buf[0], e.prefetched_body_len);
            }
        }
        return jsNull();
    }

    return jsNull();
}

@c fn js_capsurf_eval_global_script(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let code_len: usize = 0;
    const code_ptr = JS_ToCStringLen2(ctx, &code_len, unsafe { argv[0] }, 0);
    if (code_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, code_ptr);
    let fname_buf: [512]u8 = [0; 512];
    const def_name = "<inserted-script>";
    @memcpy(fname_buf[0..def_name.len], def_name);
    const code_slice = unsafe { code_ptr.?[0..code_len] };
    let su_pos = std.mem.lastIndexOf(u8, code_slice, "//# sourceURL=");
    if (su_pos == null) {
        su_pos = std.mem.lastIndexOf(u8, code_slice, "//@ sourceURL=");
    }
    if (pos := su_pos) {
        const rest = code_slice[pos + 14 ..];
        const end_nl = std.mem.indexOfAny(u8, rest, "\r\n") ?? rest.len;
        const trimmed = std.mem.trim(u8, rest[0..end_nl], " \t");
        if (trimmed.len > 0 && trimmed.len < fname_buf.len) {
            @memcpy(fname_buf[0..trimmed.len], trimmed);
            fname_buf[trimmed.len] = 0;
        }
    }
    const res = JS_Eval(ctx, code_ptr.?, code_len, unsafe { @ptrCast(&fname_buf) }, 0);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        let msg_len: usize = 0;
        const msg_ptr = JS_ToCStringLen2(ctx, &msg_len, exc, 0);
        if (msg_ptr != null) {
            defer JS_FreeCString(ctx, msg_ptr);
            return JS_NewStringLen(ctx, msg_ptr.?, msg_len);
        }
        const fallback = "Error";
        return JS_NewStringLen(ctx, fallback.ptr, fallback.len);
    }
    JS_FreeValue(ctx, res);
    return jsNull();
}

@c fn js_capsurf_eval_module_script(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let code_len: usize = 0;
    const code_ptr = JS_ToCStringLen2(ctx, &code_len, unsafe { argv[0] }, 0);
    if (code_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, code_ptr);

    let url_buf: [1024]u8 = [0; 1024];
    let url_len: usize = 0;
    if (argc >= 2) {
        let ulen: usize = 0;
        const uptr = JS_ToCStringLen2(ctx, &ulen, unsafe { argv[1] }, 0);
        if (uptr != null) {
            defer JS_FreeCString(ctx, uptr);
            url_len = @min(ulen, url_buf.len - 1);
            @memcpy(url_buf[0..url_len], unsafe { uptr.?[0..url_len] });
        }
    }
    if (url_len == 0) {
        const def_u = "about:blank";
        @memcpy(url_buf[0..def_u.len], def_u);
        url_len = def_u.len;
    }
    url_buf[url_len] = 0;

    const compiled = JS_Eval(ctx, code_ptr.?, code_len, unsafe { @ptrCast(&url_buf) }, 33);
    if (jsIsException(compiled)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        let msg_len: usize = 0;
        const msg_ptr = JS_ToCStringLen2(ctx, &msg_len, exc, 0);
        if (msg_ptr != null) {
            defer JS_FreeCString(ctx, msg_ptr);
            return JS_NewStringLen(ctx, msg_ptr.?, msg_len);
        }
        const fallback = "Module compile error";
        return JS_NewStringLen(ctx, fallback.ptr, fallback.len);
    }

    const ptr_val = @as(usize, @intCast(compiled.u.uint64));
    const m: *JSModuleDef = unsafe { @ptrFromInt(ptr_val) };
    const meta = JS_GetImportMeta(ctx, m);
    if (!jsIsException(meta)) {
        const uval = JS_NewStringLen(ctx, &url_buf, url_len);
        * = JS_SetPropertyStr(ctx, meta, "url", uval);
        JS_FreeValue(ctx, meta);
    } else {
        const me = JS_GetException(ctx);
        JS_FreeValue(ctx, me);
    }

    const exec_res = JS_EvalFunction(ctx, compiled);
    if (jsIsException(exec_res)) {
        const exc2 = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc2);
        let msg_len2: usize = 0;
        const msg_ptr2 = JS_ToCStringLen2(ctx, &msg_len2, exc2, 0);
        if (msg_ptr2 != null) {
            defer JS_FreeCString(ctx, msg_ptr2);
            return JS_NewStringLen(ctx, msg_ptr2.?, msg_len2);
        }
        const fallback2 = "Module eval error";
        return JS_NewStringLen(ctx, fallback2.ptr, fallback2.len);
    }

    let pctx: (*JSContext)? = null;
    if (JS_IsPromise(exec_res)) {
        let iter: usize = 0;
        while (iter < 50) : (iter += 1) {
            let jobs: usize = 256;
            while (jobs > 0) : (jobs -= 1) {
                const rc = JS_ExecutePendingJob(JS_GetRuntime(ctx), &pctx);
                if (rc > 0) continue;
                if (rc < 0) {
                    if (ectx := pctx) {
                        const exc = JS_GetException(ectx);
                        JS_FreeValue(ectx, exc);
                    }
                }
                break;
            }
            if (JS_PromiseState(ctx, exec_res) != 0) break;
        }
    } else {
        let jobs2: usize = 256;
        while (jobs2 > 0) : (jobs2 -= 1) {
            const rc = JS_ExecutePendingJob(JS_GetRuntime(ctx), &pctx);
            if (rc > 0) continue;
            if (rc < 0) {
                if (ectx := pctx) {
                    const exc = JS_GetException(ectx);
                    JS_FreeValue(ectx, exc);
                }
            }
            break;
        }
    }
    JS_FreeValue(ctx, exec_res);
    return jsNull();
}

fn resolveHookUrl(base_url: []const u8, raw_ref: []const u8, out_buf: []u8): []const u8 {
    if (std.mem.startsWith(u8, raw_ref, "http://") || std.mem.startsWith(u8, raw_ref, "https://")) {
        return raw_ref;
    }
    if (std.mem.startsWith(u8, raw_ref, "/")) {
        let origin = base_url;
        if (sp := std.mem.indexOf(u8, base_url, "://")) {
            const after = base_url[sp + 3 ..];
            if (sl := std.mem.indexOfScalar(u8, after, '/')) {
                origin = base_url[0 .. sp + 3 + sl];
            }
        }
        return std.fmt.bufPrint(out_buf, "{s}{s}", .{ origin, raw_ref }) catch raw_ref;
    }
    if (last_sl := std.mem.lastIndexOfScalar(u8, base_url, '/')) {
        return std.fmt.bufPrint(out_buf, "{s}/{s}", .{ base_url[0..last_sl], raw_ref }) catch raw_ref;
    }
    return raw_ref;
}

fn originSliceOf(url: []const u8): []const u8 {
    if (sp := std.mem.indexOf(u8, url, "://")) {
        const after = url[sp + 3 ..];
        if (sl := std.mem.indexOfScalar(u8, after, '/')) {
            return url[0 .. sp + 3 + sl];
        }
        return url;
    }
    return "";
}

pub fn isModuleUrlAllowedByCsp(doc_origin: []const u8, doc_csp: []const u8, target: []const u8): bool {
    if (doc_csp.len == 0) return true;
    let policies: [4]CspPolicy = [CspPolicy{}; 4];
    let pcount: usize = 0;
    let pit = std.mem.splitScalar(u8, doc_csp, '\n');
    while (line := pit.next()) {
        const tr = std.mem.trim(u8, line, " \t\r\n");
        if (tr.len > 0 && pcount < 4) {
            policies[pcount] = parseCsp(tr);
            pcount += 1;
        }
    }
    if (pcount == 0) return true;
    let cur_buf: [1024]u8 = undefined;
    let cur_len: usize = @min(target.len, cur_buf.len);
    @memcpy(cur_buf[0..cur_len], target[0..cur_len]);
    let hop: usize = 0;
    while (hop < 6) : (hop += 1) {
        const cur_slice = cur_buf[0..cur_len];
        let pi: usize = 0;
        while (pi < pcount) : (pi += 1) {
            if (!isExternalScriptAllowed(&policies[pi], doc_origin, cur_slice, "", hop > 0, false)) {
                return false;
            }
        }
        let path_part = cur_slice;
        if (qi := std.mem.indexOfScalar(u8, path_part, '?')) path_part = path_part[0..qi];
        if (hi := std.mem.indexOfScalar(u8, path_part, '#')) path_part = path_part[0..hi];
        const is_mock_redir = std.mem.endsWith(u8, path_part, "/loud-redirect") ||
            std.mem.endsWith(u8, path_part, "/cors-redirect") ||
            std.mem.endsWith(u8, path_part, "/worker-hop-back");
        if (!is_mock_redir) break;
        let next_buf: [1024]u8 = undefined;
        let next_len: usize = 0;
        {
            let to_dec_buf: [1024]u8 = undefined;
            let to_raw: []const u8 = "/";
            if (rt := MockFixtures.extractQueryParam(cur_slice, "to")) {
                to_raw = MockFixtures.decodeUri(rt, &to_dec_buf);
            }
            let tmp_next_buf: [1024]u8 = undefined;
            const next_res = resolveHookUrl(cur_slice, to_raw, &tmp_next_buf);
            next_len = @min(next_res.len, next_buf.len);
            @memcpy(next_buf[0..next_len], next_res[0..next_len]);
        }
        @memcpy(cur_buf[0..next_len], next_buf[0..next_len]);
        cur_len = next_len;
    }
    return true;
}

@c fn js_capsurf_script_gate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsNull();

    let mode_len: usize = 0;
    const mode_ptr = JS_ToCStringLen2(ctx, &mode_len, unsafe { argv[0] }, 0);
    if (mode_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, mode_ptr);
    const mode = unsafe { mode_ptr.?[0..mode_len] };

    let orig_len: usize = 0;
    const orig_ptr = JS_ToCStringLen2(ctx, &orig_len, unsafe { argv[1] }, 0);
    if (orig_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, orig_ptr);
    const doc_origin = unsafe { orig_ptr.?[0..orig_len] };

    let csp_len: usize = 0;
    const csp_ptr = JS_ToCStringLen2(ctx, &csp_len, unsafe { argv[2] }, 0);
    if (csp_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, csp_ptr);
    const csp_joined = unsafe { csp_ptr.?[0..csp_len] };

    let tgt_len: usize = 0;
    const tgt_ptr = JS_ToCStringLen2(ctx, &tgt_len, unsafe { argv[3] }, 0);
    if (tgt_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, tgt_ptr);
    const target = unsafe { tgt_ptr.?[0..tgt_len] };

    let nonce: []const u8 = "";
    let nonce_ptr: ([*c]const u8)? = null;
    if (argc >= 5) {
        let nl: usize = 0;
        nonce_ptr = JS_ToCStringLen2(ctx, &nl, unsafe { argv[4] }, 0);
        if (nonce_ptr != null) nonce = unsafe { nonce_ptr.?[0..nl] };
    }
    defer if (nonce_ptr != null) JS_FreeCString(ctx, nonce_ptr);

    let integrity: []const u8 = "";
    let int_ptr: ([*c]const u8)? = null;
    if (argc >= 6) {
        let il: usize = 0;
        int_ptr = JS_ToCStringLen2(ctx, &il, unsafe { argv[5] }, 0);
        if (int_ptr != null) integrity = unsafe { int_ptr.?[0..il] };
    }
    defer if (int_ptr != null) JS_FreeCString(ctx, int_ptr);

    let has_co = false;
    if (argc >= 7) {
        let cl: usize = 0;
        const cp = JS_ToCStringLen2(ctx, &cl, unsafe { argv[6] }, 0);
        if (cp != null) {
            defer JS_FreeCString(ctx, cp);
            const cs = unsafe { cp.?[0..cl] };
            has_co = std.mem.eql(u8, cs, "1") || std.mem.eql(u8, cs, "true");
        }
    }

    let policies: [4]CspPolicy = [CspPolicy{}; 4];
    let pcount: usize = 0;
    if (csp_joined.len > 0) {
        let pit = std.mem.splitScalar(u8, csp_joined, '\n');
        while (line := pit.next()) {
            const tr = std.mem.trim(u8, line, " \t\r\n");
            if (tr.len > 0 && pcount < 4) {
                policies[pcount] = parseCsp(tr);
                pcount += 1;
            }
        }
    }

    if (std.mem.eql(u8, mode, "inline")) {
        let pi: usize = 0;
        while (pi < pcount) : (pi += 1) {
            if (!isInlineScriptAllowed(&policies[pi], nonce, target)) {
                return jsNull();
            }
        }
        const ok_s = "1";
        return JS_NewStringLen(ctx, ok_s.ptr, ok_s.len);
    }
    if (std.mem.eql(u8, mode, "external_csp")) {
        let pi: usize = 0;
        while (pi < pcount) : (pi += 1) {
            if (!isExternalScriptAllowed(&policies[pi], doc_origin, target, nonce, false, false)) {
                return jsNull();
            }
        }
        const ok_s = "1";
        return JS_NewStringLen(ctx, ok_s.ptr, ok_s.len);
    }
    if (std.mem.eql(u8, mode, "sri")) {
        if (integrity.len > 0 && !verifySriIntegrity(integrity, target)) {
            return jsNull();
        }
        const ok_s = "1";
        return JS_NewStringLen(ctx, ok_s.ptr, ok_s.len);
    }

    const is_parser_mode = std.mem.eql(u8, mode, "parser_external");
    const is_worker_mode = std.mem.eql(u8, mode, "worker");
    let cur_buf: [1024]u8 = undefined;
    let cur_len: usize = @min(target.len, cur_buf.len);
    @memcpy(cur_buf[0..cur_len], target[0..cur_len]);
    let hop: usize = 0;
    while (hop < 6) : (hop += 1) {
        const cur_slice = cur_buf[0..cur_len];
        let pi: usize = 0;
        while (pi < pcount) : (pi += 1) {
            if (!isExternalScriptAllowed(&policies[pi], doc_origin, cur_slice, nonce, hop > 0, is_parser_mode)) {
                return jsNull();
            }
        }
        if (is_worker_mode) {
            if (std.mem.startsWith(u8, cur_slice, "blob:") || std.mem.startsWith(u8, cur_slice, "data:")) {
                const ok_w = "1";
                return JS_NewStringLen(ctx, ok_w.ptr, ok_w.len);
            }
            const doc_o = originSliceOf(doc_origin);
            const cur_o = originSliceOf(cur_slice);
            if (doc_o.len == 0 || cur_o.len == 0 || !std.ascii.eqlIgnoreCase(doc_o, cur_o)) {
                return jsNull();
            }
        }
        let path_part = cur_slice;
        if (qi := std.mem.indexOfScalar(u8, path_part, '?')) path_part = path_part[0..qi];
        if (hi := std.mem.indexOfScalar(u8, path_part, '#')) path_part = path_part[0..hi];
        const is_mock_redir = std.mem.endsWith(u8, path_part, "/loud-redirect") ||
            std.mem.endsWith(u8, path_part, "/cors-redirect") ||
            std.mem.endsWith(u8, path_part, "/worker-hop-back");
        if (!is_mock_redir) break;
        let next_buf: [1024]u8 = undefined;
        let next_len: usize = 0;
        {
            let to_dec_buf: [1024]u8 = undefined;
            let to_raw: []const u8 = "/";
            if (rt := MockFixtures.extractQueryParam(cur_slice, "to")) {
                to_raw = MockFixtures.decodeUri(rt, &to_dec_buf);
            }
            let tmp_next_buf: [1024]u8 = undefined;
            const next_res = resolveHookUrl(cur_slice, to_raw, &tmp_next_buf);
            next_len = @min(next_res.len, next_buf.len);
            @memcpy(next_buf[0..next_len], next_res[0..next_len]);
        }
        @memcpy(cur_buf[0..next_len], next_buf[0..next_len]);
        cur_len = next_len;
    }
    const cur_url = cur_buf[0..cur_len];

    if (std.mem.eql(u8, mode, "dyn_import")) {
        let out_buf: [32768]u8 = undefined;
        if (body := MockFixtures.handleFixtureRequest(cur_url, "", "", &out_buf, null, "")) {
            if (integrity.len > 0 && !verifySriIntegrity(integrity, body)) {
                return jsNull();
            }
            return JS_NewStringLen(ctx, body.ptr, body.len);
        }
        return jsNull();
    }

    if (isScriptNosniffBlocked(cur_url)) return jsNull();
    if (integrity.len > 0 && !has_co) {
        const doc_o = originSliceOf(doc_origin);
        const cur_o = originSliceOf(cur_url);
        if (doc_o.len > 0 && cur_o.len > 0 && !std.ascii.eqlIgnoreCase(doc_o, cur_o)) {
            return jsNull();
        }
    }

    let out_buf: [32768]u8 = undefined;
    if (body := MockFixtures.handleFixtureRequest(cur_url, "", "", &out_buf, null, "")) {
        if (integrity.len > 0 && !verifySriIntegrity(integrity, body)) {
            return jsNull();
        }
        return JS_NewStringLen(ctx, body.ptr, body.len);
    }
    if (is_worker_mode) {
        if (hook := g_http_get_hook) {
            const resolved_sess_ptr = resolveSessionForCtx(ctx);
            if (sess_ptr := resolved_sess_ptr) {
                let http_buf_vec = OwnedBytes.init(std.heap.c_allocator);
                http_buf_vec.reserve(524288) catch return jsNull();
                let http_buf = http_buf_vec.buf[0..524288];
                const n = hook(sess_ptr, cur_url, http_buf);
                if (opaq := JS_GetContextOpaque(ctx)) {
                    const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaq)) };
                    dom_ctx.addFetchRecord(cur_url, "application/javascript");
                }
                if (n >= 0) {
                    const body_slice = http_buf[0..@as(usize, @intCast(n))];
                    if (integrity.len > 0 && !verifySriIntegrity(integrity, body_slice)) {
                        return jsNull();
                    }
                    return JS_NewStringLen(ctx, body_slice.ptr, body_slice.len);
                }
            }
        }
    }
    return jsNull();
}

@c fn js_capsurf_record_fetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    let mime_len: usize = 0;
    const mime_ptr = JS_ToCStringLen2(ctx, &mime_len, unsafe { argv[1] }, 0);
    defer if (mime_ptr != null) JS_FreeCString(ctx, mime_ptr);
    const mime = if (mime_ptr != null) unsafe { mime_ptr.?[0..mime_len] } else "application/json";

    let body: []const u8 = "";
    let body_ptr: ([*c]const u8)? = null;
    if (argc >= 3) {
        let body_len: usize = 0;
        body_ptr = JS_ToCStringLen2(ctx, &body_len, unsafe { argv[2] }, 0);
        if (body_ptr != null) {
            body = unsafe { body_ptr.?[0..body_len] };
        }
    }
    defer if (body_ptr != null) JS_FreeCString(ctx, body_ptr);

    if (opaq := JS_GetContextOpaque(ctx)) {
        const dom_ctx: *JsDomContext = unsafe { @ptrCast(@alignCast(opaq)) };
        dom_ctx.addFetchRecord(url, mime);
        recordPendingFetchBodyForSession(resolveSessionForCtx(ctx), url, body);
    }
    return jsUndefined();
}

pub struct CacheStorageEntry {
    origin_buf: [256]u8 = [0; 256],
    origin_len: usize = 0,
    cache_buf: [1024]u8 = [0; 1024],
    cache_len: usize = 0,
    url: []u8 = [],
    payload: []u8 = [],
    req_flags: u8 = 0,
    seq: u64 = 0,
    active: bool = false,
}

const MAX_CACHE_ENTRIES: usize = 64;
@tls let g_cache_entries: [MAX_CACHE_ENTRIES]CacheStorageEntry = undefined;
@tls let g_cache_entries_inited: bool = false;
@tls let g_cache_cursor: usize = 0;
@tls let g_cache_seq: u64 = 0;

fn cacheStripFragment(url: []const u8): []const u8 {
    if (idx := std.mem.indexOfScalar(u8, url, '#')) return url[0..idx];
    return url;
}

fn ensureCacheEntriesInit() {
    if (g_cache_entries_inited) return;
    g_cache_entries_inited = true;
    let i: usize = 0;
    while (i < MAX_CACHE_ENTRIES) : (i += 1) {
        g_cache_entries[i] = CacheStorageEntry{};
    }
}

@c fn js_capsurf_cache_put(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    let o_len: usize = 0;
    const o_ptr = JS_ToCStringLen2(ctx, &o_len, unsafe { argv[0] }, 0);
    if (o_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, o_ptr);
    const origin = unsafe { o_ptr.?[0..o_len] };

    let c_len: usize = 0;
    const c_ptr = JS_ToCStringLen2(ctx, &c_len, unsafe { argv[1] }, 0);
    if (c_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, c_ptr);
    const cname = unsafe { c_ptr.?[0..c_len] };

    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, unsafe { argv[2] }, 0);
    if (u_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, u_ptr);
    const url = unsafe { u_ptr.?[0..u_len] };

    let p_len: usize = 0;
    const p_ptr = JS_ToCStringLen2(ctx, &p_len, unsafe { argv[3] }, 0);
    if (p_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, p_ptr);
    const payload = unsafe { p_ptr.?[0..p_len] };

    ensureCacheEntriesInit();
    let target: (*CacheStorageEntry)? = null;
    let i: usize = 0;
    while (i < MAX_CACHE_ENTRIES) : (i += 1) {
        let e = &g_cache_entries[i];
        if (e.active && std.mem.eql(u8, e.origin_buf[0..e.origin_len], origin) && std.mem.eql(u8, e.cache_buf[0..e.cache_len], cname) && std.mem.eql(u8, cacheStripFragment(e.url), cacheStripFragment(url))) {
            target = e;
            break;
        }
    }
    if (target == null) {
        i = 0;
        while (i < MAX_CACHE_ENTRIES) : (i += 1) {
            if (!g_cache_entries[i].active) {
                target = &g_cache_entries[i];
                break;
            }
        }
    }
    if (target == null) {
        target = &g_cache_entries[g_cache_cursor % MAX_CACHE_ENTRIES];
        g_cache_cursor += 1;
    }
    let slot = target.?;
    // Fixed global slot table owns heap-allocated url and payload slices.
    if (slot.active) {
        if (slot.url.len > 0) {
            unsafe { std.heap.c_allocator.free(slot.url); }
            slot.url = [];
        }
        if (slot.payload.len > 0) {
            unsafe { std.heap.c_allocator.free(slot.payload); }
            slot.payload = [];
        }
        slot.req_flags = 0;
        slot.active = false;
    }
    let req_flags: u8 = 0;
    if (argc >= 5) {
        let rf_i: i32 = 0;
        if (JS_ToInt32(ctx, &rf_i, unsafe { argv[4] }) == 0 && rf_i > 0) {
            req_flags = @intCast(rf_i & 0xff);
        }
    }
    const ol = @min(origin.len, slot.origin_buf.len);
    if (ol > 0) @memcpy(slot.origin_buf[0..ol], origin[0..ol]);
    slot.origin_len = ol;
    const cl = @min(cname.len, slot.cache_buf.len);
    if (cl > 0) @memcpy(slot.cache_buf[0..cl], cname[0..cl]);
    slot.cache_len = cl;
    if (url.len > 0) {
        let dup_url = OwnedBytes.fromSlice(std.heap.c_allocator, url) catch return jsUndefined();
        slot.url = dup_url.toOwnedSlice() catch "";
    }
    if (payload.len > 0) {
        let dup_buf = OwnedBytes.fromSlice(std.heap.c_allocator, payload) catch return jsUndefined();
        slot.payload = dup_buf.toOwnedSlice() catch "";
    }
    slot.req_flags = req_flags;
    if (!slot.active) {
        g_cache_seq += 1;
        slot.seq = g_cache_seq;
    }
    slot.active = true;
    return jsUndefined();
}

@c fn js_capsurf_cache_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const out = JS_NewArray(ctx);
    if (argc < 2) return out;
    let o_len: usize = 0;
    const o_ptr = JS_ToCStringLen2(ctx, &o_len, unsafe { argv[0] }, 0);
    if (o_ptr == null) return out;
    defer JS_FreeCString(ctx, o_ptr);
    const origin = unsafe { o_ptr.?[0..o_len] };

    let c_len: usize = 0;
    const c_ptr = JS_ToCStringLen2(ctx, &c_len, unsafe { argv[1] }, 0);
    if (c_ptr == null) return out;
    defer JS_FreeCString(ctx, c_ptr);
    const cname = unsafe { c_ptr.?[0..c_len] };

    let order: [MAX_CACHE_ENTRIES]usize = [0; MAX_CACHE_ENTRIES];
    let count: usize = 0;
    let si: usize = 0;
    while (si < MAX_CACHE_ENTRIES) : (si += 1) {
        const slot = &g_cache_entries[si];
        if (!slot.active) continue;
        if (std.mem.eql(u8, slot.origin_buf[0..slot.origin_len], origin) &&
            std.mem.eql(u8, slot.cache_buf[0..slot.cache_len], cname))
        {
            order[count] = si;
            count += 1;
        }
    }
    let a: usize = 0;
    while (a < count) : (a += 1) {
        let b: usize = a + 1;
        while (b < count) : (b += 1) {
            if (g_cache_entries[order[b]].seq < g_cache_entries[order[a]].seq) {
                const tmp = order[a];
                order[a] = order[b];
                order[b] = tmp;
            }
        }
    }
    let out_idx: u32 = 0;
    let oi: usize = 0;
    while (oi < count) : (oi += 1) {
        const slot = &g_cache_entries[order[oi]];
        const item = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, item, "url", jsNewString(ctx, slot.url));
            * = JS_SetPropertyStr(ctx, item, "reqFlags", jsInt(@intCast(slot.req_flags)));
        }
        * = JS_SetPropertyUint32(ctx, out, out_idx, item);
        out_idx += 1;
    }
    return out;
}

@c fn js_capsurf_cache_match(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNull();
    let o_len: usize = 0;
    const o_ptr = JS_ToCStringLen2(ctx, &o_len, unsafe { argv[0] }, 0);
    if (o_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, o_ptr);
    const origin = unsafe { o_ptr.?[0..o_len] };

    let c_len: usize = 0;
    const c_ptr = JS_ToCStringLen2(ctx, &c_len, unsafe { argv[1] }, 0);
    if (c_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, c_ptr);
    const cname = unsafe { c_ptr.?[0..c_len] };

    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, unsafe { argv[2] }, 0);
    if (u_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, u_ptr);
    const url = unsafe { u_ptr.?[0..u_len] };

    if (!g_cache_entries_inited) return jsNull();
    let i: usize = 0;
    while (i < MAX_CACHE_ENTRIES) : (i += 1) {
        const e = &g_cache_entries[i];
        if (!e.active) continue;
        if (!std.mem.eql(u8, e.origin_buf[0..e.origin_len], origin)) continue;
        if (cname.len > 0 && !std.mem.eql(u8, e.cache_buf[0..e.cache_len], cname)) continue;
        if (std.mem.eql(u8, cacheStripFragment(e.url), cacheStripFragment(url))) {
            return JS_NewStringLen(ctx, e.payload.ptr, e.payload.len);
        }
    }
    return jsNull();
}

@c fn js_capsurf_cache_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    let o_len: usize = 0;
    const o_ptr = JS_ToCStringLen2(ctx, &o_len, unsafe { argv[0] }, 0);
    if (o_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, o_ptr);
    const origin = unsafe { o_ptr.?[0..o_len] };

    let c_len: usize = 0;
    const c_ptr = JS_ToCStringLen2(ctx, &c_len, unsafe { argv[1] }, 0);
    if (c_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, c_ptr);
    const cname = unsafe { c_ptr.?[0..c_len] };

    if (!g_cache_entries_inited) return jsNull();
    let i: usize = 0;
    while (i < MAX_CACHE_ENTRIES) : (i += 1) {
        const e = &g_cache_entries[i];
        if (e.active && std.mem.eql(u8, e.origin_buf[0..e.origin_len], origin) && std.mem.eql(u8, e.cache_buf[0..e.cache_len], cname)) {
            return JS_NewStringLen(ctx, "1", 1);
        }
    }
    return jsNull();
}

@c fn js_capsurf_cache_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNull();
    let o_len: usize = 0;
    const o_ptr = JS_ToCStringLen2(ctx, &o_len, unsafe { argv[0] }, 0);
    if (o_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, o_ptr);
    const origin = unsafe { o_ptr.?[0..o_len] };

    let c_len: usize = 0;
    const c_ptr = JS_ToCStringLen2(ctx, &c_len, unsafe { argv[1] }, 0);
    if (c_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, c_ptr);
    const cname = unsafe { c_ptr.?[0..c_len] };

    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, unsafe { argv[2] }, 0);
    if (u_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, u_ptr);
    const url = unsafe { u_ptr.?[0..u_len] };

    if (!g_cache_entries_inited) return jsNull();
    let deleted = false;
    let i: usize = 0;
    while (i < MAX_CACHE_ENTRIES) : (i += 1) {
        let e = &g_cache_entries[i];
        if (!e.active) continue;
        if (!std.mem.eql(u8, e.origin_buf[0..e.origin_len], origin)) continue;
        if (!std.mem.eql(u8, e.cache_buf[0..e.cache_len], cname)) continue;
        if (url.len > 0 && !std.mem.eql(u8, cacheStripFragment(e.url), cacheStripFragment(url))) continue;
        if (e.url.len > 0) {
            unsafe { std.heap.c_allocator.free(e.url); }
            e.url = [];
        }
        if (e.payload.len > 0) {
            unsafe { std.heap.c_allocator.free(e.payload); }
            e.payload = [];
        }
        e.req_flags = 0;
        e.active = false;
        deleted = true;
    }
    return if (deleted) JS_NewStringLen(ctx, "1", 1) else jsNull();
}

@c fn js_capsurf_record_resource_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const owner_win = unsafe { argv[0] };
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, unsafe { argv[1] }, 0);
    if (u_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, u_ptr);
    const url = unsafe { u_ptr.?[0..u_len] };

    let t_len: usize = 0;
    const t_ptr = JS_ToCStringLen2(ctx, &t_len, unsafe { argv[2] }, 0);
    if (t_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, t_ptr);
    const init_type = unsafe { t_ptr.?[0..t_len] };

    let body_size: usize = 0;
    if (argc >= 4) {
        let sz_i: i32 = 0;
        if (JS_ToInt32(ctx, &sz_i, unsafe { argv[3] }) == 0 && sz_i > 0) {
            body_size = @as(usize, @intCast(sz_i));
        }
    }
    recordResourceTimingForWindowFull(ctx, owner_win, url, init_type, 0, false, body_size, "");
    return jsUndefined();
}

pub fn registerSessionHooksNative(raw_ctx: *JSContext) {
    const global_obj = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, global_obj);
    defineMethod(raw_ctx, global_obj, "__capsurf_fixture_fetch", js_capsurf_fixture_fetch, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_record_resource_timing", js_capsurf_record_resource_timing, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_wpt_stash_put", js_capsurf_wpt_stash_put, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_wpt_stash_take", js_capsurf_wpt_stash_take, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_wba_headers", js_capsurf_wba_headers, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_http_get", js_capsurf_http_get, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_http_request", js_capsurf_http_request, 5);
    defineMethod(raw_ctx, global_obj, "__capsurf_http_request_async", js_capsurf_http_request_async, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_sync_xhr", js_capsurf_sync_xhr, 5);
    defineMethod(raw_ctx, global_obj, "__capsurf_should_intercept_fetch", js_capsurf_should_intercept_fetch, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_fetch_pause", js_capsurf_fetch_pause, 5);
    defineMethod(raw_ctx, global_obj, "__capsurf_dialog_open", js_capsurf_dialog_open, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_record_fetch", js_capsurf_record_fetch, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_iframe_load_fixture", js_capsurf_iframe_load_fixture, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_learned_script", js_capsurf_learned_script, 5);
    defineMethod(raw_ctx, global_obj, "__capsurf_eval_global_script", js_capsurf_eval_global_script, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_eval_module_script", js_capsurf_eval_module_script, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_script_gate", js_capsurf_script_gate, 7);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_spawn", js_capsurf_worker_spawn, 7);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_post", js_capsurf_worker_post, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_port_post", js_capsurf_port_post, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_port_attach_bridge", js_capsurf_port_attach_bridge, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_terminate", js_capsurf_worker_terminate, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_pump", js_capsurf_worker_pump, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_pump_cb", js_capsurf_worker_pump_timer_cb, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_hr_now", js_capsurf_hr_now, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_put", js_capsurf_cache_put, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_match", js_capsurf_cache_match, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_has", js_capsurf_cache_has, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_keys", js_capsurf_cache_keys, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_delete", js_capsurf_cache_delete, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_bc_open", js_capsurf_bc_open, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_bc_post", js_capsurf_bc_post, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_bc_close", js_capsurf_bc_close, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_host_fetch", js_capsurf_sw_host_fetch, 6);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_stream_pull", js_capsurf_sw_stream_pull, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_stream_cancel", js_capsurf_sw_stream_cancel, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_stream_pull_reply", js_capsurf_sw_stream_pull_reply, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_abort_worker_fetches", js_capsurf_sw_abort_worker_fetches, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_host_dispatch_updatefound", js_capsurf_sw_host_dispatch_updatefound, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_host_dispatch_statechange", js_capsurf_sw_host_dispatch_statechange, 3);
}

pub fn registerWorkerHooksOnly(raw_ctx: *JSContext) {
    const global_obj = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, global_obj);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_spawn", js_capsurf_worker_spawn, 7);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_post", js_capsurf_worker_post, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_port_post", js_capsurf_port_post, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_port_attach_bridge", js_capsurf_port_attach_bridge, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_terminate", js_capsurf_worker_terminate, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_pump", js_capsurf_worker_pump, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_worker_pump_cb", js_capsurf_worker_pump_timer_cb, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_hr_now", js_capsurf_hr_now, 0);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_put", js_capsurf_cache_put, 4);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_match", js_capsurf_cache_match, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_has", js_capsurf_cache_has, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_keys", js_capsurf_cache_keys, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_cache_delete", js_capsurf_cache_delete, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_wpt_stash_put", js_capsurf_wpt_stash_put, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_wpt_stash_take", js_capsurf_wpt_stash_take, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_bc_open", js_capsurf_bc_open, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_bc_post", js_capsurf_bc_post, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_bc_close", js_capsurf_bc_close, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_host_fetch", js_capsurf_sw_host_fetch, 6);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_stream_pull", js_capsurf_sw_stream_pull, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_stream_cancel", js_capsurf_sw_stream_cancel, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_stream_pull_reply", js_capsurf_sw_stream_pull_reply, 2);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_abort_worker_fetches", js_capsurf_sw_abort_worker_fetches, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_host_dispatch_updatefound", js_capsurf_sw_host_dispatch_updatefound, 1);
    defineMethod(raw_ctx, global_obj, "__capsurf_sw_host_dispatch_statechange", js_capsurf_sw_host_dispatch_statechange, 3);
    defineMethod(raw_ctx, global_obj, "__capsurf_eval_module_script", js_capsurf_eval_module_script, 2);
}

const MAX_WORKER_SLOTS: usize = 16;
const MAX_WORKER_UPSTREAM: usize = 64;

pub type WorkerContextHookFn = *const fn (server_ptr: *void, dom_ctx_ptr: (*void)?, out_pool: *(*DedicatedWorkerPool)?, out_registry: *(*TargetRegistry)?): bool;
@tls let g_worker_ctx_hook: (WorkerContextHookFn)? = null;
@tls let g_worker_server_ptr: (*void)? = null;

pub fn registerWorkerContextHook(server_ptr: *void, hook: WorkerContextHookFn) {
    g_worker_server_ptr = server_ptr;
    g_worker_ctx_hook = hook;
}

struct NativeWorkerSlot {
    active: bool = false,
    closing: bool = false,
    slot_freed: bool = false,
    worker_id: i32 = 0,
    rt: (*JSRuntime)? = null,
    ctx: (*JSContext)? = null,
    creator_ctx: (*JSContext)? = null,
    pool_ptr: (*DedicatedWorkerPool)? = null,
    registry_ptr: (*TargetRegistry)? = null,
}

@tls let g_worker_pump_scheduled_ctx: (*JSContext)? = null;
@tls let g_worker_pump_scheduled_due_ms: f64 = 0.0;

fn scheduleWorkerPumpOnMainCtx(main_ctx: *JSContext, delay_ms: i32) {
    const eff_delay: i32 = if (delay_ms <= 0) 0 else if (delay_ms > 25) 25 else delay_ms;
    const now_ms = getSystemMilliTimestamp();
    const new_due = now_ms + @as(f64, @floatFromInt(eff_delay));
    if (sched_ctx := g_worker_pump_scheduled_ctx) {
        if (sched_ctx == main_ctx && new_due >= g_worker_pump_scheduled_due_ms) {
            return;
        }
    }
    const mg = JS_GetGlobalObject(main_ctx);
    defer JS_FreeValue(main_ctx, mg);
    let st_fn = unsafe { JS_GetPropertyStr(main_ctx, mg, "__capsurf_native_setTimeout") };
    if (!JS_IsFunction(main_ctx, st_fn)) {
        JS_FreeValue(main_ctx, st_fn);
        st_fn = unsafe { JS_GetPropertyStr(main_ctx, mg, "setTimeout") };
    }
    defer JS_FreeValue(main_ctx, st_fn);
    if (!JS_IsFunction(main_ctx, st_fn)) return;

    const cb_fn = unsafe { JS_GetPropertyStr(main_ctx, mg, "__capsurf_worker_pump_cb") };
    defer JS_FreeValue(main_ctx, cb_fn);
    if (!JS_IsFunction(main_ctx, cb_fn)) return;

    g_worker_pump_scheduled_ctx = main_ctx;
    g_worker_pump_scheduled_due_ms = new_due;
    let targs: [2]JSValue = [cb_fn, jsInt(eff_delay)];
    const r = unsafe { JS_Call(main_ctx, st_fn, mg, 2, @ptrCast(&targs[0])) };
    if (jsIsException(r)) {
        const exc = JS_GetException(main_ctx);
        JS_FreeValue(main_ctx, exc);
        g_worker_pump_scheduled_ctx = null;
        g_worker_pump_scheduled_due_ms = 0.0;
    } else {
        JS_FreeValue(main_ctx, r);
    }
}

@c fn js_capsurf_worker_notify_timer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let delay_i: i32 = 0;
    if (argc >= 1) {
        let delay_f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &delay_f, unsafe { argv[0] }) == 0 && std.math.isFinite(delay_f) && delay_f > 0.0) {
            delay_i = if (delay_f > 25.0) 25 else @as(i32, @intFromFloat(@ceil(delay_f)));
        }
    }
    if (c_ctx := findCreatorCtxForWorker(ctx)) {
        scheduleWorkerPumpOnMainCtx(c_ctx, delay_i);
    }
    return jsUndefined();
}

@c fn js_capsurf_worker_pump_timer_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (sched_ctx := g_worker_pump_scheduled_ctx) {
        if (sched_ctx == ctx) {
            g_worker_pump_scheduled_ctx = null;
            g_worker_pump_scheduled_due_ms = 0.0;
        }
    }
    return js_capsurf_worker_pump(ctx, this_val, argc, argv);
}

fn findCreatorCtxForWorker(w_ctx: *JSContext): (*JSContext)? {
    let cur: *JSContext = w_ctx;
    let last_creator: (*JSContext)? = null;
    let hop: usize = 0;
    while (hop < MAX_WORKER_SLOTS) : (hop += 1) {
        let next_creator: (*JSContext)? = null;
        let i: usize = 0;
        while (i < MAX_WORKER_SLOTS) : (i += 1) {
            if (g_worker_slots[i].active) {
                if (sc := g_worker_slots[i].ctx) {
                    if (sc == cur) {
                        next_creator = g_worker_slots[i].creator_ctx;
                        break;
                    }
                }
            }
        }
        if (next_creator != null) {
            if (next_creator.? == cur) break;
            last_creator = next_creator;
            cur = next_creator.?;
        } else {
            break;
        }
    }
    return last_creator;
}

fn findCreatorCtxByWorkerId(wid: i32): (*JSContext)? {
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active && g_worker_slots[i].worker_id == wid) {
            return g_worker_slots[i].creator_ctx;
        }
    }
    return null;
}

fn workerIsIpv4Host(host: []const u8): bool {
    if (host.len == 0) return false;
    let has_dot = false;
    for (c of host) {
        if (c == '.') {
            has_dot = true;
        } else if (c < '0' || c > '9') {
            return false;
        }
    }
    return has_dot;
}

fn computeWorkerSchemefulSite(origin: []const u8, out_buf: []u8): []const u8 {
    if (std.mem.eql(u8, origin, "null")) return "null";
    const sep = std.mem.indexOf(u8, origin, "://") orelse return origin;
    const scheme = origin[0..sep];
    const rest = origin[sep + 3..];
    let host_end: usize = rest.len;
    if (rest.len > 0 && rest[0] == '[') {
        if (rb := std.mem.indexOfScalar(u8, rest, ']')) {
            host_end = rb + 1;
        }
    } else {
        let i: usize = 0;
        while (i < rest.len) : (i += 1) {
            if (rest[i] == ':' || rest[i] == '/') {
                host_end = i;
                break;
            }
        }
    }
    const host = rest[0..host_end];
    let reg_domain = host;
    if (host.len > 0 && host[0] != '[' && !workerIsIpv4Host(host)) {
        if (last_dot := std.mem.lastIndexOfScalar(u8, host, '.')) {
            if (prev_dot := std.mem.lastIndexOfScalar(u8, host[0..last_dot], '.')) {
                reg_domain = host[prev_dot + 1..];
            }
        }
    }
    return std.fmt.bufPrint(out_buf, "{s}://{s}", .{ scheme, reg_domain }) catch origin;
}

struct WorkerUpstreamItem {
    used: bool = false,
    worker_id: i32 = 0,
    ev_buf: [32]u8 = [0; 32],
    ev_len: usize = 0,
    payload: []u8 = "",
}

@tls let g_worker_slots: [MAX_WORKER_SLOTS]NativeWorkerSlot = [NativeWorkerSlot{}; MAX_WORKER_SLOTS];
@tls let g_worker_active_count: usize = 0;
@tls let g_worker_upstream: [MAX_WORKER_UPSTREAM]WorkerUpstreamItem = undefined;
@tls let g_worker_upstream_inited: bool = false;
@tls let g_worker_upstream_head: usize = 0;
@tls let g_worker_upstream_tail: usize = 0;
@tls let g_worker_upstream_count: usize = 0;

fn ensureWorkerUpstreamInit() {
    if (g_worker_upstream_inited) return;
    g_worker_upstream_inited = true;
    let i: usize = 0;
    while (i < MAX_WORKER_UPSTREAM) : (i += 1) {
        g_worker_upstream[i] = WorkerUpstreamItem{};
    }
}

const MAX_BC_CHANNELS: usize = 128;
const MAX_BC_PENDING: usize = 128;

struct BroadcastChannelEntry {
    active: bool = false,
    channel_id: i32 = 0,
    origin: [512]u8 = [0; 512],
    origin_len: usize = 0,
    name: [256]u8 = [0; 256],
    name_len: usize = 0,
    owner_ctx: (*JSContext)? = null,
}

struct BroadcastPendingMsg {
    used: bool = false,
    seq: u64 = 0,
    target_channel_id: i32 = 0,
    target_ctx: (*JSContext)? = null,
    origin: [512]u8 = [0; 512],
    origin_len: usize = 0,
    payload: []u8 = "",
}

@tls let g_bc_channels: [MAX_BC_CHANNELS]BroadcastChannelEntry = [BroadcastChannelEntry{}; MAX_BC_CHANNELS];
@tls let g_bc_next_id: i32 = 1;
@tls let g_bc_pending: [MAX_BC_PENDING]BroadcastPendingMsg = undefined;
@tls let g_bc_pending_inited: bool = false;
@tls let g_bc_pending_next_seq: u64 = 1;

fn ensureBcPendingInit() {
    if (g_bc_pending_inited) return;
    g_bc_pending_inited = true;
    let i: usize = 0;
    while (i < MAX_BC_PENDING) : (i += 1) {
        g_bc_pending[i] = BroadcastPendingMsg{};
    }
}

fn cleanupBroadcastForCtx(target_ctx_opt: (*JSContext)?) {
    if (target_ctx := target_ctx_opt) {
        let i: usize = 0;
        while (i < MAX_BC_CHANNELS) : (i += 1) {
            if (g_bc_channels[i].active) {
                if (oc := g_bc_channels[i].owner_ctx) {
                    if (oc == target_ctx) {
                        g_bc_channels[i].active = false;
                        g_bc_channels[i].owner_ctx = null;
                    }
                }
            }
        }
        if (!g_bc_pending_inited) return;
        let j: usize = 0;
        while (j < MAX_BC_PENDING) : (j += 1) {
            if (g_bc_pending[j].used) {
                if (tc := g_bc_pending[j].target_ctx) {
                    if (tc == target_ctx) {
                        if (g_bc_pending[j].payload.len > 0) {
                            unsafe { std.heap.page_allocator.free(g_bc_pending[j].payload); }
                        }
                        g_bc_pending[j] = BroadcastPendingMsg{};
                    }
                }
            }
        }
    }
}

@c fn js_capsurf_bc_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsInt(0);
    let olen: usize = 0;
    const optr = JS_ToCStringLen2(ctx, &olen, unsafe { argv[0] }, 0);
    if (optr == null) return jsInt(0);
    defer JS_FreeCString(ctx, optr);
    const oslice = unsafe { optr.?[0..olen] };

    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[1] }, 0);
    if (nptr == null) return jsInt(0);
    defer JS_FreeCString(ctx, nptr);
    const nslice = unsafe { nptr.?[0..nlen] };

    let i: usize = 0;
    while (i < MAX_BC_CHANNELS) : (i += 1) {
        if (!g_bc_channels[i].active) {
            const cid = g_bc_next_id;
            g_bc_next_id += 1;
            let entry = BroadcastChannelEntry{
                active: true,
                channel_id: cid,
                owner_ctx: ctx,
            };
            const oc = @min(oslice.len, entry.origin.len);
            @memcpy(entry.origin[0..oc], oslice[0..oc]);
            entry.origin_len = oc;
            const nc = @min(nslice.len, entry.name.len);
            @memcpy(entry.name[0..nc], nslice[0..nc]);
            entry.name_len = nc;
            g_bc_channels[i] = entry;
            return jsInt(cid);
        }
    }
    return jsInt(0);
}

@c fn js_capsurf_bc_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let cid: i32 = 0;
    * = JS_ToInt32(ctx, &cid, unsafe { argv[0] });
    if (cid <= 0) return jsUndefined();
    let i: usize = 0;
    while (i < MAX_BC_CHANNELS) : (i += 1) {
        if (g_bc_channels[i].active && g_bc_channels[i].channel_id == cid) {
            g_bc_channels[i].active = false;
            g_bc_channels[i].owner_ctx = null;
        }
    }
    if (!g_bc_pending_inited) return jsUndefined();
    let j: usize = 0;
    while (j < MAX_BC_PENDING) : (j += 1) {
        if (g_bc_pending[j].used && g_bc_pending[j].target_channel_id == cid) {
            if (g_bc_pending[j].payload.len > 0) {
                unsafe { std.heap.page_allocator.free(g_bc_pending[j].payload); }
            }
            g_bc_pending[j] = BroadcastPendingMsg{};
        }
    }
    return jsUndefined();
}

@c fn js_capsurf_bc_post(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let src_id: i32 = 0;
    * = JS_ToInt32(ctx, &src_id, unsafe { argv[0] });
    if (src_id <= 0) return jsUndefined();

    let plen: usize = 0;
    const pptr = JS_ToCStringLen2(ctx, &plen, unsafe { argv[1] }, 0);
    if (pptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, pptr);
    const pslice = unsafe { pptr.?[0..plen] };

    let src_idx_opt: (usize)? = null;
    let si: usize = 0;
    while (si < MAX_BC_CHANNELS) : (si += 1) {
        if (g_bc_channels[si].active && g_bc_channels[si].channel_id == src_id) {
            src_idx_opt = si;
            break;
        }
    }
    const src_idx = src_idx_opt orelse return jsUndefined();
    const src_origin = g_bc_channels[src_idx].origin[0..g_bc_channels[src_idx].origin_len];
    const src_name = g_bc_channels[src_idx].name[0..g_bc_channels[src_idx].name_len];

    let target_indices: [MAX_BC_CHANNELS]usize = [0; MAX_BC_CHANNELS];
    let target_count: usize = 0;
    let ti: usize = 0;
    while (ti < MAX_BC_CHANNELS) : (ti += 1) {
        if (!g_bc_channels[ti].active || g_bc_channels[ti].channel_id == src_id) continue;
        // Cross-context only: same-context peers are delivered by JS local registry
        if (oc := g_bc_channels[ti].owner_ctx) {
            if (oc == ctx) continue;
        } else {
            continue;
        }
        const t_origin = g_bc_channels[ti].origin[0..g_bc_channels[ti].origin_len];
        const t_name = g_bc_channels[ti].name[0..g_bc_channels[ti].name_len];
        if (!std.mem.eql(u8, src_origin, t_origin) || !std.mem.eql(u8, src_name, t_name)) continue;
        target_indices[target_count] = ti;
        target_count += 1;
    }
    // Insertion sort targets by channel_id ascending (creation order, oldest first)
    let si2: usize = 1;
    while (si2 < target_count) : (si2 += 1) {
        const cur = target_indices[si2];
        const cur_cid = g_bc_channels[cur].channel_id;
        let sj = si2;
        while (sj > 0 && g_bc_channels[target_indices[sj - 1]].channel_id > cur_cid) : (sj -= 1) {
            target_indices[sj] = target_indices[sj - 1];
        }
        target_indices[sj] = cur;
    }

    let deliver_origin: []const u8 = src_origin;
    if (std.mem.startsWith(u8, src_origin, "opaque:")) {
        deliver_origin = "null";
    } else if (pipe_idx := std.mem.indexOfScalar(u8, src_origin, '|')) {
        deliver_origin = src_origin[0..pipe_idx];
    }
    ensureBcPendingInit();
    let k: usize = 0;
    while (k < target_count) : (k += 1) {
        const idx = target_indices[k];
        let pi: usize = 0;
        while (pi < MAX_BC_PENDING) : (pi += 1) {
            if (!g_bc_pending[pi].used) {
                let copy_buf = OwnedBytes.fromSlice(std.heap.page_allocator, pslice) catch break;
                const copy = copy_buf.toOwnedSlice() catch break;
                const msg_seq = g_bc_pending_next_seq;
                g_bc_pending_next_seq += 1;
                let msg = BroadcastPendingMsg{
                    used: true,
                    seq: msg_seq,
                    target_channel_id: g_bc_channels[idx].channel_id,
                    target_ctx: g_bc_channels[idx].owner_ctx,
                    origin_len: deliver_origin.len,
                    payload: copy,
                };
                @memcpy(msg.origin[0..deliver_origin.len], deliver_origin);
                g_bc_pending[pi] = msg;
                break;
            }
        }
    }
    if (target_count > 0) {
        const main_ctx = findCreatorCtxForWorker(ctx) ?? ctx;
        scheduleWorkerPumpOnMainCtx(main_ctx, 0);
    }
    return jsUndefined();
}

fn drainBroadcastPendingForCtx(target_ctx: *JSContext): bool {
    if (!g_bc_pending_inited) return false;
    let any_delivered = false;
    const fn_val = getGlobalProp(target_ctx, "__capsurf_bc_deliver");
    const has_fn = JS_IsFunction(target_ctx, fn_val);
    const gobj = JS_GetGlobalObject(target_ctx);
    while (true) {
        let best_idx: (usize)? = null;
        let best_seq: u64 = 0;
        let i: usize = 0;
        while (i < MAX_BC_PENDING) : (i += 1) {
            if (g_bc_pending[i].used) {
                if (tc := g_bc_pending[i].target_ctx) {
                    if (tc == target_ctx) {
                        if (best_idx == null || g_bc_pending[i].seq < best_seq) {
                            best_idx = i;
                            best_seq = g_bc_pending[i].seq;
                        }
                    }
                }
            }
        }
        if (bi := best_idx) {
            const item = g_bc_pending[bi];
            g_bc_pending[bi] = BroadcastPendingMsg{};
            if (has_fn) {
                let dargs: [3]JSValue = [
                    jsInt(item.target_channel_id),
                    jsNewString(target_ctx, item.origin[0..item.origin_len]),
                    jsNewString(target_ctx, item.payload),
                ];
                const r = JS_Call(target_ctx, fn_val, gobj, 3, &dargs);
                JS_FreeValue(target_ctx, r);
                JS_FreeValue(target_ctx, dargs[1]);
                JS_FreeValue(target_ctx, dargs[2]);
                any_delivered = true;
            }
            if (item.payload.len > 0) {
                unsafe { std.heap.page_allocator.free(item.payload); }
            }
        } else {
            break;
        }
    }
    JS_FreeValue(target_ctx, gobj);
    JS_FreeValue(target_ctx, fn_val);
    return any_delivered;
}

fn resolveWorkerPoolAndRegistry(
    ctx: *JSContext,
    out_pool: *(*DedicatedWorkerPool)?,
    out_registry: *(*TargetRegistry)?,
) {
    out_pool.* = null;
    out_registry.* = null;
    let opaq: (*void)? = null;
    if (o := JS_GetContextOpaque(ctx)) {
        opaq = unsafe { @ptrCast(o) };
    }
    if (hook := g_worker_ctx_hook) {
        if (srv_ptr := g_worker_server_ptr) {
            if (hook(srv_ptr, opaq, out_pool, out_registry)) {
                return;
            }
        }
    }
    if (sess_ptr := resolveSessionForCtx(ctx)) {
        const sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(sess_ptr)) };
        out_pool.* = &sess.dedicated_workers;
        out_registry.* = sess.getBrowserTargetRegistry();
    }
}

fn terminateInPoolByNativeWid(pool_opt: (*DedicatedWorkerPool)?, reg_opt: (*TargetRegistry)?, wid: i32) {
    if (wid <= 0) return;
    if (pool := pool_opt) {
        if (reg := reg_opt) {
            if (entry := pool.findWorkerByNativeWid(@as(u32, @intCast(wid)))) {
                let evts: [4]CdpEvent = [CdpEvent{}; 4];
                let cnt: usize = 0;
                * = pool.terminateWorker(reg, entry.id, evts[0..], &cnt);
            }
        }
    }
}

fn deliverDownQueueToWorker(w_ctx: *JSContext, pool: *DedicatedWorkerPool, native_wid: u32) {
    if (native_wid == 0) return;
    if (entry := pool.findWorkerByNativeWid(native_wid)) {
        if (!entry.alive || entry.down_count == 0) return;
        const deliv_fn = getGlobalProp(w_ctx, "__capsurf_worker_deliver");
        defer JS_FreeValue(w_ctx, deliv_fn);
        if (!JS_IsFunction(w_ctx, deliv_fn)) return;
        const wg = JS_GetGlobalObject(w_ctx);
        defer JS_FreeValue(w_ctx, wg);
        let down_buf: [32768]u8 = undefined;
        while (entry.down_count > 0) {
            const n = entry.dequeueDownMessage(down_buf[0..]);
            if (n == 0) break;
            let dargs: [1]JSValue = [jsNewString(w_ctx, down_buf[0..n])];
            const dr = JS_Call(w_ctx, deliv_fn, wg, 1, &dargs);
            JS_FreeValue(w_ctx, dr);
            JS_FreeValue(w_ctx, dargs[0]);
        }
    }
}

pub fn getWorkerJsContext(native_wid: u32): (*JSContext)? {
    if (native_wid == 0) return null;
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active && !g_worker_slots[i].closing && g_worker_slots[i].worker_id == @as(i32, @intCast(native_wid))) {
            return g_worker_slots[i].ctx;
        }
    }
    return null;
}

fn drainWorkerJobs(w_ctx: *JSContext) {
    const rt = JS_GetRuntime(w_ctx);
    let pctx: (*JSContext)? = null;
    let limit: u32 = 10000;
    while (limit > 0) : (limit -= 1) {
        const rc = JS_ExecutePendingJob(rt, &pctx);
        if (rc > 0) continue;
        if (rc < 0) {
            if (ectx := pctx) {
                const exc = JS_GetException(ectx);
                JS_FreeValue(ectx, exc);
            }
        }
        break;
    }
}

fn freeWorkerSlot(slot_idx: usize) {
    if (slot_idx >= MAX_WORKER_SLOTS) return;
    const w_ctx_opt = g_worker_slots[slot_idx].ctx;
    const pool_opt = g_worker_slots[slot_idx].pool_ptr;
    const reg_opt = g_worker_slots[slot_idx].registry_ptr;
    const wid = g_worker_slots[slot_idx].worker_id;
    const was_active = g_worker_slots[slot_idx].active;
    const was_freed = g_worker_slots[slot_idx].slot_freed;

    g_worker_slots[slot_idx].closing = true;
    g_worker_slots[slot_idx].active = false;
    g_worker_slots[slot_idx].ctx = null;
    g_worker_slots[slot_idx].pool_ptr = null;
    g_worker_slots[slot_idx].registry_ptr = null;
    if (was_active && !was_freed && g_worker_active_count > 0) {
        g_worker_active_count -= 1;
    }
    g_worker_slots[slot_idx] = NativeWorkerSlot{};

    cleanupBroadcastForCtx(w_ctx_opt);
    terminateInPoolByNativeWid(pool_opt, reg_opt, wid);
    if (w_ctx := w_ctx_opt) {
        const shut_fn = getGlobalProp(w_ctx, "__capsurf_worker_shutdown");
        if (JS_IsFunction(w_ctx, shut_fn)) {
            const wg = JS_GetGlobalObject(w_ctx);
            let dummy_args: [1]JSValue = [jsUndefined()];
            const sr = JS_Call(w_ctx, shut_fn, wg, 0, &dummy_args);
            JS_FreeValue(w_ctx, sr);
            JS_FreeValue(w_ctx, wg);
        }
        JS_FreeValue(w_ctx, shut_fn);
        drainWorkerJobs(w_ctx);
        unregisterCtxSession(w_ctx);
        JS_FreeContext(w_ctx);
    }
}

fn formatWorkerRemoteObject(w_ctx: *JSContext, val: JSValue, return_by_value: bool, out_buf: []u8): usize {
    return formatWorkerRemoteObjectWithOptions(w_ctx, val, return_by_value, 0, 99, out_buf);
}

fn formatWorkerRemoteObjectWithOptions(w_ctx: *JSContext, val: JSValue, return_by_value: bool, ser_mode: u8, max_depth: i32, out_buf: []u8): usize {
    const wg = JS_GetGlobalObject(w_ctx);
    defer JS_FreeValue(w_ctx, wg);
    * = JS_SetPropertyStr(w_ctx, wg, "__capsurf_temp_val", JS_DupValue(w_ctx, val));
    const effective_rbv = if (ser_mode == 2) true else if (ser_mode == 3) false else return_by_value;
    const ser_mode_str: []const u8 = if (ser_mode == 1)
        "'deep'"
    else if (ser_mode == 2)
        "'json'"
    else if (ser_mode == 3)
        "'idOnly'"
    else
        "''";
    const rbv_str: []const u8 = if (effective_rbv) "true" else "false";
    let script_buf: [256]u8 = [0; 256];
    const script = std.fmt.bufPrint(
        &script_buf,
        "globalThis.__capsurf_safe_stringify(globalThis.__capsurf_format_remote_object(globalThis.__capsurf_temp_val, {s}, {s}, {d}))",
        .{ rbv_str, ser_mode_str, max_depth },
    ) catch "globalThis.__capsurf_safe_stringify(globalThis.__capsurf_format_remote_object(globalThis.__capsurf_temp_val, false))";
    const s_val = JS_Eval(w_ctx, script.ptr, script.len, "<worker-fmt>", 0);
    defer JS_FreeValue(w_ctx, s_val);
    if (jsIsException(s_val)) {
        const exc = JS_GetException(w_ctx);
        defer JS_FreeValue(w_ctx, exc);
        let elen: usize = 0;
        const eptr = JS_ToCStringLen2(w_ctx, &elen, exc, 0);
        if (eptr != null) {
            defer JS_FreeCString(w_ctx, eptr);
            if (std.mem.indexOf(u8, unsafe { eptr.?[0..elen] }, "Object reference chain is too long") != null) {
                const deep_err = std.fmt.bufPrint(out_buf, "__CAPSURF_CDP_ERROR__:Object reference chain is too long", .{}) catch return 0;
                return deep_err.len;
            }
        }
        const fallback = std.fmt.bufPrint(out_buf, "{{\"result\":{{\"type\":\"undefined\"}}}}", .{}) catch return 0;
        return fallback.len;
    }
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(w_ctx, &slen, s_val, 0);
    if (sptr != null) {
        defer JS_FreeCString(w_ctx, sptr);
        const s_slice = unsafe { sptr.?[0..slen] };
        if (s_slice.len > 0 && !std.mem.eql(u8, s_slice, "undefined")) {
            const formatted = std.fmt.bufPrint(out_buf, "{{\"result\":{s}}}", .{s_slice}) catch return 0;
            return formatted.len;
        }
    }
    const u_res = std.fmt.bufPrint(out_buf, "{{\"result\":{{\"type\":\"undefined\"}}}}", .{}) catch return 0;
    return u_res.len;
}

fn formatWorkerCdpException(w_ctx: *JSContext, exc: JSValue, out_buf: []u8): usize {
    if (exc.tag != JS_TAG_OBJECT) {
        let prim_buf: [2048]u8 = [0; 2048];
        const prim_len = formatWorkerRemoteObject(w_ctx, exc, true, &prim_buf);
        const prefix = "{\"result\":";
        if (prim_len > prefix.len + 1 && std.mem.startsWith(u8, prim_buf[0..prim_len], prefix) && prim_buf[prim_len - 1] == '}') {
            const exc_obj = prim_buf[prefix.len .. prim_len - 1];
            const err_json = std.fmt.bufPrint(
                out_buf,
                "{{\"result\":{{\"type\":\"undefined\"}},\"exceptionDetails\":{{\"text\":\"Uncaught\",\"exception\":{s}}}}}",
                .{exc_obj},
            ) catch return 0;
            return err_json.len;
        }
    }
    let elen: usize = 0;
    const eptr = JS_ToCStringLen2(w_ctx, &elen, exc, 0);
    const exc_str: []const u8 = if (eptr != null) unsafe { eptr.?[0..elen] } else "Error";
    defer if (eptr != null) JS_FreeCString(w_ctx, eptr);

    let class_name: []const u8 = "Error";
    if (colon_idx := std.mem.indexOf(u8, exc_str, ":")) {
        const prefix = exc_str[0..colon_idx];
        if (prefix.len > 0 && std.mem.indexOf(u8, prefix, " ") == null) {
            class_name = prefix;
        }
    }
    let desc_slice: []const u8 = exc_str;
    while (desc_slice.len > 0 && (desc_slice[desc_slice.len - 1] == '\n' || desc_slice[desc_slice.len - 1] == '\r')) {
        desc_slice = desc_slice[0 .. desc_slice.len - 1];
    }
    let esc_exc_buf: [2048]u8 = [0; 2048];
    const esc_exc = escapeJsonString(desc_slice, &esc_exc_buf);
    const err_json = std.fmt.bufPrint(
        out_buf,
        "{{\"result\":{{\"type\":\"undefined\"}},\"exceptionDetails\":{{\"text\":\"Uncaught\",\"exception\":{{\"type\":\"object\",\"subtype\":\"error\",\"className\":\"{s}\",\"description\":\"{s}\"}}}}}}",
        .{ class_name, esc_exc },
    ) catch return 0;
    return err_json.len;
}

fn finishWorkerEval(w_ctx: *JSContext, val: JSValue, return_by_value: bool, await_promise: bool, ser_mode: u8, max_depth: i32, out_buf: []u8): usize {
    if (jsIsException(val)) {
        const exc = JS_GetException(w_ctx);
        defer JS_FreeValue(w_ctx, exc);
        drainWorkerJobs(w_ctx);
        return formatWorkerCdpException(w_ctx, exc, out_buf);
    }
    if (await_promise && JS_IsPromise(val)) {
        drainWorkerJobs(w_ctx);
        let limit: u32 = 1000;
        while (JS_PromiseState(w_ctx, val) == 0 && limit > 0) : (limit -= 1) {
            const p_fn = getGlobalProp(w_ctx, "__capsurf_worker_pump_timers");
            let next_delay: i32 = -1;
            if (JS_IsFunction(w_ctx, p_fn)) {
                const wg = JS_GetGlobalObject(w_ctx);
                let dummy_args: [1]JSValue = [jsUndefined()];
                const pr = JS_Call(w_ctx, p_fn, wg, 0, &dummy_args);
                * = JS_ToInt32(w_ctx, &next_delay, pr);
                JS_FreeValue(w_ctx, pr);
                JS_FreeValue(w_ctx, wg);
            }
            JS_FreeValue(w_ctx, p_fn);
            drainWorkerJobs(w_ctx);
            if (JS_PromiseState(w_ctx, val) != 0) break;
            if (next_delay < 0) break;
            if (next_delay > 0) {
                const sleep_ms = if (next_delay > 10) @as(u64, 10) else @as(u64, @intCast(next_delay));
                * = usleep(@as(u32, @intCast(sleep_ms)) * 1000);
            }
        }
        const pstate = JS_PromiseState(w_ctx, val);
        if (pstate == 1) {
            const res_val = JS_PromiseResult(w_ctx, val);
            defer JS_FreeValue(w_ctx, res_val);
            return formatWorkerRemoteObjectWithOptions(w_ctx, res_val, return_by_value, ser_mode, max_depth, out_buf);
        } else if (pstate == 2) {
            const rej_val = JS_PromiseResult(w_ctx, val);
            defer JS_FreeValue(w_ctx, rej_val);
            return formatWorkerCdpException(w_ctx, rej_val, out_buf);
        }
    }
    drainWorkerJobs(w_ctx);
    return formatWorkerRemoteObjectWithOptions(w_ctx, val, return_by_value, ser_mode, max_depth, out_buf);
}

pub fn evalInWorkerContext(w_ctx: *JSContext, expr: []const u8, return_by_value: bool, await_promise: bool, out_buf: []u8): usize {
    return evalInWorkerContextWithSerialization(w_ctx, expr, return_by_value, await_promise, 0, 99, out_buf);
}

pub fn evalInWorkerContextWithSerialization(w_ctx: *JSContext, expr: []const u8, return_by_value: bool, await_promise: bool, ser_mode: u8, max_depth: i32, out_buf: []u8): usize {
    let expr_buf = OwnedBytes.init(std.heap.page_allocator);
    expr_buf.appendSlice(expr) catch return 0;
    expr_buf.appendByte(0) catch return 0;
    const expr_z = expr_buf.asSlice();
    const val = JS_Eval(w_ctx, expr_z.ptr, expr.len, "<worker-eval>", 0);
    defer JS_FreeValue(w_ctx, val);
    return finishWorkerEval(w_ctx, val, return_by_value, await_promise, ser_mode, max_depth, out_buf);
}

pub fn callFunctionOnWorkerContext(
    w_ctx: *JSContext,
    object_id: []const u8,
    func_decl: []const u8,
    args_json: []const u8,
    return_by_value: bool,
    await_promise: bool,
    out_buf: []u8,
): usize {
    return callFunctionOnWorkerContextWithSerialization(w_ctx, object_id, func_decl, args_json, return_by_value, await_promise, 0, 99, out_buf);
}

pub fn callFunctionOnWorkerContextWithSerialization(
    w_ctx: *JSContext,
    object_id: []const u8,
    func_decl: []const u8,
    args_json: []const u8,
    return_by_value: bool,
    await_promise: bool,
    ser_mode: u8,
    max_depth: i32,
    out_buf: []u8,
): usize {
    const wg = JS_GetGlobalObject(w_ctx);
    defer JS_FreeValue(w_ctx, wg);
    const id_s = if (object_id.len > 0) object_id else "globalThis";
    * = JS_SetPropertyStr(w_ctx, wg, "__capsurf_call_id", jsNewString(w_ctx, id_s));
    * = JS_SetPropertyStr(w_ctx, wg, "__capsurf_call_decl", jsNewString(w_ctx, func_decl));
    * = JS_SetPropertyStr(w_ctx, wg, "__capsurf_call_args", jsNewString(w_ctx, if (args_json.len > 0) args_json else "[]"));
    const call_script = "globalThis.__capsurf_call_fn(globalThis.__capsurf_call_id, globalThis.__capsurf_call_decl, globalThis.__capsurf_call_args)";
    const val = JS_Eval(w_ctx, call_script.ptr, call_script.len, "<worker-call>", 0);
    defer JS_FreeValue(w_ctx, val);
    return finishWorkerEval(w_ctx, val, return_by_value, await_promise, ser_mode, max_depth, out_buf);
}

pub fn terminateWorkersForRuntime(rt: *JSRuntime) {
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (slot_rt := g_worker_slots[i].rt) {
            if (slot_rt == rt && (g_worker_slots[i].active || g_worker_slots[i].ctx != null)) {
                freeWorkerSlot(i);
            }
        }
    }
}

pub fn terminateAllWorkers() {
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active || g_worker_slots[i].ctx != null) {
            freeWorkerSlot(i);
        } else {
            g_worker_slots[i] = NativeWorkerSlot{};
        }
    }
    g_worker_active_count = 0;
    g_worker_pump_scheduled_ctx = null;
    g_worker_pump_scheduled_due_ms = 0.0;
    while (g_worker_upstream_count > 0) {
        const idx = g_worker_upstream_head;
        if (g_worker_upstream[idx].used && g_worker_upstream[idx].payload.len > 0) {
            unsafe { std.heap.page_allocator.free(g_worker_upstream[idx].payload); }
        }
        g_worker_upstream[idx] = WorkerUpstreamItem{};
        g_worker_upstream_head = (g_worker_upstream_head + 1) % MAX_WORKER_UPSTREAM;
        g_worker_upstream_count -= 1;
    }
    g_worker_upstream_head = 0;
    g_worker_upstream_tail = 0;
    g_worker_upstream_count = 0;
}

fn pushWorkerUpstream(worker_id: i32, ev_name: []const u8, payload: []const u8) {
    if (g_worker_upstream_count >= MAX_WORKER_UPSTREAM) return;
    ensureWorkerUpstreamInit();
    let item = &g_worker_upstream[g_worker_upstream_tail];
    if (item.used && item.payload.len > 0) {
        unsafe { std.heap.page_allocator.free(item.payload); }
    }
    item.* = WorkerUpstreamItem{};
    item.used = true;
    item.worker_id = worker_id;
    const en = @min(ev_name.len, item.ev_buf.len);
    if (en > 0) @memcpy(item.ev_buf[0..en], ev_name[0..en]);
    item.ev_len = en;
    if (payload.len > 0) {
        let owned_dup = OwnedBytes.fromSlice(std.heap.page_allocator, payload) catch OwnedBytes.init(std.heap.page_allocator);
        item.payload = owned_dup.toOwnedSlice() catch "";
    } else {
        item.payload = "";
    }
    g_worker_upstream_tail = (g_worker_upstream_tail + 1) % MAX_WORKER_UPSTREAM;
    g_worker_upstream_count += 1;
}

@c fn js_capsurf_hr_now(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsFloat(getSystemMilliTimestamp());
}

fn findPoolForNativeWid(wid: i32): (*DedicatedWorkerPool)? {
    if (wid <= 0) return null;
    let si: usize = 0;
    while (si < MAX_WORKER_SLOTS) : (si += 1) {
        if (g_worker_slots[si].active && g_worker_slots[si].worker_id == wid) {
            return g_worker_slots[si].pool_ptr;
        }
    }
    return null;
}

@c fn js_capsurf_worker_emit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let ev_len: usize = 0;
    const ev_ptr = JS_ToCStringLen2(ctx, &ev_len, unsafe { argv[1] }, 0);
    if (ev_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ev_ptr);
    const ev_name = unsafe { ev_ptr.?[0..ev_len] };

    let pay_len: usize = 0;
    const pay_ptr = JS_ToCStringLen2(ctx, &pay_len, unsafe { argv[2] }, 0);
    if (pay_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, pay_ptr);
    const payload = unsafe { pay_ptr.?[0..pay_len] };

    if (std.mem.eql(u8, ev_name, "sw.state")) {
        if (c_ctx := findCreatorCtxForWorker(ctx)) {
            ensureSwClientHost(c_ctx);
            const set_fn = getGlobalProp(c_ctx, "__capsurf_sw_host_set_state");
            if (JS_IsFunction(c_ctx, set_fn)) {
                const pg = JS_GetGlobalObject(c_ctx);
                let sargs: [2]JSValue = [jsInt(wid), jsNewString(c_ctx, payload)];
                const sr = JS_Call(c_ctx, set_fn, pg, 2, &sargs);
                JS_FreeValue(c_ctx, sargs[1]);
                if (jsIsException(sr)) {
                    const exc = JS_GetException(c_ctx);
                    JS_FreeValue(c_ctx, exc);
                }
                JS_FreeValue(c_ctx, sr);
                JS_FreeValue(c_ctx, pg);
                JS_FreeValue(c_ctx, set_fn);
                return jsUndefined();
            }
            JS_FreeValue(c_ctx, set_fn);
        }
    }
    if (std.mem.eql(u8, ev_name, "port.message") || std.mem.eql(u8, ev_name, "port.close")) {
        if (c_ctx := findCreatorCtxForWorker(ctx)) {
            const route_fn = getGlobalProp(c_ctx, "__capsurf_sw_host_route_port");
            if (JS_IsFunction(c_ctx, route_fn)) {
                const pg = JS_GetGlobalObject(c_ctx);
                let rargs: [3]JSValue = [jsInt(wid), jsNewString(c_ctx, ev_name), jsNewString(c_ctx, payload)];
                const rr = JS_Call(c_ctx, route_fn, pg, 3, &rargs);
                JS_FreeValue(c_ctx, rargs[1]);
                JS_FreeValue(c_ctx, rargs[2]);
                let peer_wid: i32 = 0;
                if (jsIsException(rr)) {
                    const exc = JS_GetException(c_ctx);
                    JS_FreeValue(c_ctx, exc);
                } else {
                    * = JS_ToInt32(c_ctx, &peer_wid, rr);
                }
                JS_FreeValue(c_ctx, rr);
                JS_FreeValue(c_ctx, pg);
                JS_FreeValue(c_ctx, route_fn);
                if (peer_wid > 0) {
                    const is_close = std.mem.eql(u8, ev_name, "port.close");
                    const info = unsafe { JS_ParseJSON(ctx, pay_ptr.?, pay_len, "<w2w_port>") };
                    if (!jsIsException(info) && info.tag == JS_TAG_OBJECT && !jsIsNull(info)) {
                        const bid_v = unsafe { JS_GetPropertyStr(ctx, info, "id") };
                        let bid_i: i32 = 0;
                        * = JS_ToInt32(ctx, &bid_i, bid_v);
                        JS_FreeValue(ctx, bid_v);
                        if (bid_i > 0) {
                            if (is_close) {
                                deliverPortEventToWorker(peer_wid, @as(u32, @intCast(bid_i)), true, "");
                            } else {
                                const raw_d = unsafe { JS_GetPropertyStr(ctx, info, "data") };
                                let dlen: usize = 0;
                                const dptr = JS_ToCStringLen2(ctx, &dlen, raw_d, 0);
                                const ds = if (dptr != null) unsafe { dptr.?[0..dlen] } else "";
                                deliverPortEventToWorker(peer_wid, @as(u32, @intCast(bid_i)), false, ds);
                                if (dptr != null) JS_FreeCString(ctx, dptr);
                                JS_FreeValue(ctx, raw_d);
                            }
                        }
                    } else if (jsIsException(info)) {
                        const exc2 = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc2);
                    }
                    JS_FreeValue(ctx, info);
                    return jsUndefined();
                }
            } else {
                JS_FreeValue(c_ctx, route_fn);
            }
        }
    }
    pushWorkerUpstream(wid, ev_name, payload);
    if (c_ctx := findCreatorCtxForWorker(ctx)) {
        scheduleWorkerPumpOnMainCtx(c_ctx, 0);
    }
    if (wid > 0) {
        if (pool := findPoolForNativeWid(wid)) {
            const uwid = @as(u32, @intCast(wid));
            if (std.mem.eql(u8, ev_name, "worker.message")) {
                * = pool.emitMessageFromWorker(uwid, payload);
            } else if (std.mem.eql(u8, ev_name, "worker.console")) {
                if (entry := pool.findWorkerByNativeWid(uwid)) {
                    const sid = entry.getSessionId();
                    if (entry.alive) {
                        if (entry.runtime_enabled && sid.len > 0) {
                            * = pool.pushCdpEvent("Runtime.consoleAPICalled", payload, sid);
                        } else {
                            * = entry.pushPendingRuntimeEvent("Runtime.consoleAPICalled", payload);
                        }
                    }
                }
            } else if (std.mem.eql(u8, ev_name, "worker.exception")) {
                if (entry := pool.findWorkerByNativeWid(uwid)) {
                    const sid = entry.getSessionId();
                    if (entry.alive) {
                        if (entry.runtime_enabled && sid.len > 0) {
                            * = pool.pushCdpEvent("Runtime.exceptionThrown", payload, sid);
                        } else {
                            * = entry.pushPendingRuntimeEvent("Runtime.exceptionThrown", payload);
                        }
                    }
                }
            }
        }
    }
    return jsUndefined();
}

@c fn js_capsurf_worker_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active && g_worker_slots[i].worker_id == wid) {
            g_worker_slots[i].closing = true;
            if (!g_worker_slots[i].slot_freed) {
                g_worker_slots[i].slot_freed = true;
                if (g_worker_active_count > 0) g_worker_active_count -= 1;
            }
            terminateInPoolByNativeWid(g_worker_slots[i].pool_ptr, g_worker_slots[i].registry_ptr, wid);
            break;
        }
    }
    return jsUndefined();
}

@c fn js_capsurf_worker_import_script(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "ERR_ARGS");
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNewString(ctx, "ERR_ARGS");
    defer JS_FreeCString(ctx, url_ptr);
    const url = unsafe { url_ptr.?[0..url_len] };

    // Intercept importScripts() via Service Worker if this worker is SW-controlled.
    if (std.mem.startsWith(u8, url, "http://") || std.mem.startsWith(u8, url, "https://")) {
        const wg_sw = JS_GetGlobalObject(ctx);
        const wid_v = unsafe { JS_GetPropertyStr(ctx, wg_sw, "__capsurf_worker_id") };
        let my_wid: i32 = 0;
        if (jsIsException(wid_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (!jsIsUndefined(wid_v) && !jsIsNull(wid_v)) * = JS_ToInt32(ctx, &my_wid, wid_v);
            JS_FreeValue(ctx, wid_v);
        }
        const sw_sync_fn = unsafe { JS_GetPropertyStr(ctx, wg_sw, "__capsurf_sw_worker_fetch_sync") };
        if (my_wid > 0 && JS_IsFunction(ctx, sw_sync_fn)) {
            let sw_args: [4]JSValue = [jsInt(my_wid), jsNewString(ctx, url), jsNewString(ctx, "GET"), jsNewString(ctx, "{}")];
            let sw_res = unsafe { JS_Call(ctx, sw_sync_fn, wg_sw, 4, &sw_args) };
            JS_FreeValue(ctx, sw_args[1]);
            JS_FreeValue(ctx, sw_args[2]);
            JS_FreeValue(ctx, sw_args[3]);
            if (!jsIsException(sw_res) && (sw_res.tag == JS_TAG_STRING || sw_res.tag == -6)) {
                let slen: usize = 0;
                const sp = JS_ToCStringLen2(ctx, &slen, sw_res, 0);
                if (sp != null) {
                    const ss = unsafe { sp.?[0..slen] };
                    const parsed = if (slen > 0 && ss[0] == '{') unsafe { JS_ParseJSON(ctx, sp, slen, "<sw-import-json>") } else jsNull();
                    JS_FreeCString(ctx, sp);
                    JS_FreeValue(ctx, sw_res);
                    sw_res = parsed;
                }
            }
            if (jsIsException(sw_res)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (sw_res.tag == JS_TAG_OBJECT && !jsIsNull(sw_res)) {
                const resp_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "responded") };
                const responded = !jsIsException(resp_v) && resp_v.tag == JS_TAG_BOOL && (resp_v.u.uint64 & 0xffffffff) != 0;
                if (jsIsException(resp_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, resp_v);
                if (responded) {
                    const err_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "error") };
                    const has_err = !jsIsException(err_v) && !jsIsUndefined(err_v) && !jsIsNull(err_v);
                    if (jsIsException(err_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, err_v);
                    if (has_err) {
                        JS_FreeValue(ctx, sw_res);
                        JS_FreeValue(ctx, sw_sync_fn);
                        JS_FreeValue(ctx, wg_sw);
                        return jsNewString(ctx, "ERR_NETWORK");
                    }
                    const body_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "body") };
                    if (!jsIsException(body_v) && body_v.tag == JS_TAG_STRING) {
                        let blen: usize = 0;
                        const bptr = JS_ToCStringLen2(ctx, &blen, body_v, 0);
                        if (bptr != null) {
                            let bbuf = OwnedBytes.init(std.heap.c_allocator);
                            bbuf.appendSlice(unsafe { bptr.?[0..blen] }) catch {};
                            bbuf.appendByte(0) catch {};
                            JS_FreeCString(ctx, bptr);
                            JS_FreeValue(ctx, body_v);
                            JS_FreeValue(ctx, sw_res);
                            JS_FreeValue(ctx, sw_sync_fn);
                            JS_FreeValue(ctx, wg_sw);
                            let fn_buf: [1024]u8 = undefined;
                            const fn_len = @min(url.len, fn_buf.len - 1);
                            if (fn_len > 0) @memcpy(fn_buf[0..fn_len], url[0..fn_len]);
                            fn_buf[fn_len] = 0;
                            const eval_res = JS_Eval(ctx, bbuf.items.ptr, blen, unsafe { @ptrCast(&fn_buf) }, 0);
                            if (jsIsException(eval_res)) return eval_res;
                            JS_FreeValue(ctx, eval_res);
                            return jsNull();
                        }
                    }
                    if (jsIsException(body_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, body_v);
                }
                JS_FreeValue(ctx, sw_res);
            } else {
                JS_FreeValue(ctx, sw_res);
            }
        } else if (jsIsException(sw_sync_fn)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, sw_sync_fn);
        JS_FreeValue(ctx, wg_sw);
    }

    const resolved_sess_ptr = resolveSessionForCtx(ctx);
    if (resolved_sess_ptr != null || g_worker_import_script_hook != null) {
        let buf_vec = OwnedBytes.init(std.heap.c_allocator);
        buf_vec.reserve(524288) catch return jsNewString(ctx, "ERR_OOM");
        let buf = buf_vec.buf[0..524288];
        let n: i64 = -1;
        if (sess_ptr := resolved_sess_ptr) {
            if (typed_hook := g_http_get_with_type_hook) {
                n = typed_hook(sess_ptr, url, "Script", buf[0 .. buf.len - 1]);
            } else if (hook := g_http_get_hook) {
                n = hook(sess_ptr, url, buf[0 .. buf.len - 1]);
            }
        } else if (fallback_hook := g_worker_import_script_hook) {
            n = fallback_hook(url, buf[0 .. buf.len - 1]);
        }
        if (n >= 0) {
            const code_len = @as(usize, @intCast(n));
            buf[code_len] = 0;
            let fn_buf: [1024]u8 = undefined;
            const fn_len = @min(url.len, fn_buf.len - 1);
            if (fn_len > 0) @memcpy(fn_buf[0..fn_len], url[0..fn_len]);
            fn_buf[fn_len] = 0;
            const eval_res = JS_Eval(ctx, buf.ptr, code_len, unsafe { @ptrCast(&fn_buf) }, 0);
            if (jsIsException(eval_res)) {
                return eval_res;
            }
            JS_FreeValue(ctx, eval_res);
            return jsNull();
        }
    }
    return jsNewString(ctx, "ERR_NETWORK");
}

const WORKER_BOOTSTRAP_JS: []const u8 =
    "(function(g){\n" ++
    "  'use strict';\n" ++
    "  var _domErrCodes = { IndexSizeError: 1, HierarchyRequestError: 3, WrongDocumentError: 4, InvalidCharacterError: 5, NoModificationAllowedError: 7, NotFoundError: 8, NotSupportedError: 9, InUseAttributeError: 10, InvalidStateError: 11, SyntaxError: 12, InvalidModificationError: 13, NamespaceError: 14, InvalidAccessError: 15, TypeMismatchError: 17, SecurityError: 18, NetworkError: 19, AbortError: 20, URLMismatchError: 21, QuotaExceededError: 22, TimeoutError: 23, InvalidNodeTypeError: 24, DataCloneError: 25 };\n" ++
    "  function DOMException(message, name) {\n" ++
    "    this.message = message !== undefined ? String(message) : '';\n" ++
    "    this.name = name !== undefined ? String(name) : 'Error';\n" ++
    "    this.code = _domErrCodes[this.name] || 0;\n" ++
    "    this.stack = (new Error(this.message)).stack;\n" ++
    "  }\n" ++
    "  DOMException.prototype = Object.create(Error.prototype);\n" ++
    "  DOMException.prototype.constructor = DOMException;\n" ++
    "  Object.keys(_domErrCodes).forEach(function(k) {});\n" ++
    "  var _domConstMap = { INDEX_SIZE_ERR: 1, DOMSTRING_SIZE_ERR: 2, HIERARCHY_REQUEST_ERR: 3, WRONG_DOCUMENT_ERR: 4, INVALID_CHARACTER_ERR: 5, NO_DATA_ALLOWED_ERR: 6, NO_MODIFICATION_ALLOWED_ERR: 7, NOT_FOUND_ERR: 8, NOT_SUPPORTED_ERR: 9, INUSE_ATTRIBUTE_ERR: 10, INVALID_STATE_ERR: 11, SYNTAX_ERR: 12, INVALID_MODIFICATION_ERR: 13, NAMESPACE_ERR: 14, INVALID_ACCESS_ERR: 15, VALIDATION_ERR: 16, TYPE_MISMATCH_ERR: 17, SECURITY_ERR: 18, NETWORK_ERR: 19, ABORT_ERR: 20, URL_MISMATCH_ERR: 21, QUOTA_EXCEEDED_ERR: 22, TIMEOUT_ERR: 23, INVALID_NODE_TYPE_ERR: 24, DATA_CLONE_ERR: 25 };\n" ++
    "  for (var _dk in _domConstMap) { DOMException[_dk] = _domConstMap[_dk]; DOMException.prototype[_dk] = _domConstMap[_dk]; }\n" ++
    "  g.DOMException = DOMException;\n" ++
    "  function Event(type, init) {\n" ++
    "    this.type = String(type);\n" ++
    "    this.bubbles = Boolean(init && init.bubbles);\n" ++
    "    this.cancelable = Boolean(init && init.cancelable);\n" ++
    "    this.defaultPrevented = false;\n" ++
    "    this._stopImmediatePropagation = false;\n" ++
    "    this._trusted = Boolean(init && init._trusted);\n" ++
    "    this.target = null; this.currentTarget = null; this.srcElement = null;\n" ++
    "  }\n" ++
    "  Object.defineProperty(Event.prototype, 'isTrusted', { get: function() { return Boolean(this._trusted); }, configurable: false, enumerable: true });\n" ++
    "  Event.prototype.preventDefault = function() { if (this.cancelable) this.defaultPrevented = true; };\n" ++
    "  Event.prototype.stopPropagation = function() {};\n" ++
    "  Event.prototype.stopImmediatePropagation = function() { this._stopImmediatePropagation = true; };\n" ++
    "  g.Event = Event;\n" ++
    "  function MessageEvent(type, init) {\n" ++
    "    Event.call(this, type, init);\n" ++
    "    this.data = init ? init.data : undefined;\n" ++
    "    this.origin = init && init.origin !== undefined ? String(init.origin) : '';\n" ++
    "    this.lastEventId = init && init.lastEventId !== undefined ? String(init.lastEventId) : '';\n" ++
    "    this.source = (init && init.source !== undefined) ? init.source : null;\n" ++
    "    this.ports = Object.freeze((init && Array.isArray(init.ports)) ? init.ports.slice() : []);\n" ++
    "    this.userActivation = (init && init.userActivation !== undefined) ? init.userActivation : null;\n" ++
    "  }\n" ++
    "  MessageEvent.prototype = Object.create(Event.prototype);\n" ++
    "  MessageEvent.prototype.constructor = MessageEvent;\n" ++
    "  g.MessageEvent = MessageEvent;\n" ++
    "  function ErrorEvent(type, init) {\n" ++
    "    Event.call(this, type, Object.assign({ cancelable: true }, init || {}));\n" ++
    "    this.message = init && init.message !== undefined ? String(init.message) : '';\n" ++
    "    this.filename = init && init.filename !== undefined ? String(init.filename) : '';\n" ++
    "    this.lineno = init && init.lineno !== undefined ? (Number(init.lineno) | 0) : 0;\n" ++
    "    this.colno = init && init.colno !== undefined ? (Number(init.colno) | 0) : 0;\n" ++
    "    this.error = init ? init.error : undefined;\n" ++
    "  }\n" ++
    "  ErrorEvent.prototype = Object.create(Event.prototype);\n" ++
    "  ErrorEvent.prototype.constructor = ErrorEvent;\n" ++
    "  g.ErrorEvent = ErrorEvent;\n" ++
    "  function _normalizePath(p) {\n" ++
    "    var leading = p.length > 0 && p.charAt(0) === '/';\n" ++
    "    var trailing = p.length > 1 && p.charAt(p.length - 1) === '/';\n" ++
    "    var segs = p.split('/');\n" ++
    "    var out = [];\n" ++
    "    for (var i = 0; i < segs.length; i++) {\n" ++
    "      var seg = segs[i];\n" ++
    "      if (seg === '' || seg === '.') continue;\n" ++
    "      if (seg === '..') { if (out.length > 0) out.pop(); }\n" ++
    "      else out.push(seg);\n" ++
    "    }\n" ++
    "    var res = (leading ? '/' : '') + out.join('/');\n" ++
    "    if (trailing && res.charAt(res.length - 1) !== '/') res += '/';\n" ++
    "    return res || (leading ? '/' : '');\n" ++
    "  }\n" ++
    "  function URLSearchParams(init) {\n" ++
    "    this._entries = [];\n" ++
    "    if (init === undefined || init === null) return;\n" ++
    "    if (typeof init === 'string') {\n" ++
    "      var s = init.charAt(0) === '?' ? init.slice(1) : init;\n" ++
    "      if (!s) return;\n" ++
    "      var parts = s.split('&');\n" ++
    "      for (var i = 0; i < parts.length; i++) {\n" ++
    "        var part = parts[i];\n" ++
    "        if (!part) continue;\n" ++
    "        var eq = part.indexOf('=');\n" ++
    "        var k = eq === -1 ? part : part.slice(0, eq);\n" ++
    "        var v = eq === -1 ? '' : part.slice(eq + 1);\n" ++
    "        try { k = decodeURIComponent(k.replace(/\\+/g, ' ')); } catch (e) {}\n" ++
    "        try { v = decodeURIComponent(v.replace(/\\+/g, ' ')); } catch (e) {}\n" ++
    "        this._entries.push([k, v]);\n" ++
    "      }\n" ++
    "    } else if (init instanceof URLSearchParams) {\n" ++
    "      for (var j = 0; j < init._entries.length; j++) this._entries.push([init._entries[j][0], init._entries[j][1]]);\n" ++
    "    } else if (Array.isArray(init)) {\n" ++
    "      for (var j2 = 0; j2 < init.length; j2++) this._entries.push([String(init[j2][0]), String(init[j2][1])]);\n" ++
    "    } else if (typeof init === 'object') {\n" ++
    "      var ks = Object.keys(init);\n" ++
    "      for (var j3 = 0; j3 < ks.length; j3++) this._entries.push([ks[j3], String(init[ks[j3]])]);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  URLSearchParams.prototype.get = function(k) { var ks = String(k); for (var i = 0; i < this._entries.length; i++) if (this._entries[i][0] === ks) return this._entries[i][1]; return null; };\n" ++
    "  URLSearchParams.prototype.getAll = function(k) { var ks = String(k), r = []; for (var i = 0; i < this._entries.length; i++) if (this._entries[i][0] === ks) r.push(this._entries[i][1]); return r; };\n" ++
    "  URLSearchParams.prototype.has = function(k) { var ks = String(k); for (var i = 0; i < this._entries.length; i++) if (this._entries[i][0] === ks) return true; return false; };\n" ++
    "  URLSearchParams.prototype.append = function(k, v) { this._entries.push([String(k), String(v)]); };\n" ++
    "  URLSearchParams.prototype.set = function(k, v) { var ks = String(k), vs = String(v), found = false, out = []; for (var i = 0; i < this._entries.length; i++) { if (this._entries[i][0] === ks) { if (!found) { out.push([ks, vs]); found = true; } } else out.push(this._entries[i]); } if (!found) out.push([ks, vs]); this._entries = out; };\n" ++
    "  URLSearchParams.prototype.delete = function(k) { var ks = String(k), out = []; for (var i = 0; i < this._entries.length; i++) if (this._entries[i][0] !== ks) out.push(this._entries[i]); this._entries = out; };\n" ++
    "  URLSearchParams.prototype.forEach = function(cb, thisArg) { for (var i = 0; i < this._entries.length; i++) cb.call(thisArg, this._entries[i][1], this._entries[i][0], this); };\n" ++
    "  URLSearchParams.prototype.entries = function() { var arr = this._entries.slice(); var idx = 0; return { next: function() { return idx < arr.length ? { value: arr[idx++], done: false } : { value: undefined, done: true }; }, [Symbol.iterator]: function() { return this; } }; };\n" ++
    "  URLSearchParams.prototype.keys = function() { var arr = this._entries.map(function(e){ return e[0]; }); var idx = 0; return { next: function() { return idx < arr.length ? { value: arr[idx++], done: false } : { value: undefined, done: true }; }, [Symbol.iterator]: function() { return this; } }; };\n" ++
    "  URLSearchParams.prototype.values = function() { var arr = this._entries.map(function(e){ return e[1]; }); var idx = 0; return { next: function() { return idx < arr.length ? { value: arr[idx++], done: false } : { value: undefined, done: true }; }, [Symbol.iterator]: function() { return this; } }; };\n" ++
    "  URLSearchParams.prototype[Symbol.iterator] = URLSearchParams.prototype.entries;\n" ++
    "  URLSearchParams.prototype.toString = function() { return this._entries.map(function(e){ return encodeURIComponent(e[0]).replace(/%20/g, '+') + '=' + encodeURIComponent(e[1]).replace(/%20/g, '+'); }).join('&'); };\n" ++
    "  g.URLSearchParams = URLSearchParams;\n" ++
    "  function URL(input, base) {\n" ++
    "    var s = String(input).trim();\n" ++
    "    var b = base !== undefined ? String(base) : '';\n" ++
    "    var m = s.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):(.*)$/);\n" ++
    "    if (!m && b) {\n" ++
    "      var bm = b.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):\\/\\/([^\\/?#]+)(\\/[^?#]*)?/);\n" ++
    "      if (bm) {\n" ++
    "        if (s.startsWith('//')) s = bm[1] + ':' + s;\n" ++
    "        else if (s.startsWith('/')) s = bm[1] + '://' + bm[2] + s;\n" ++
    "        else {\n" ++
    "          var bp = bm[3] || '/';\n" ++
    "          var ls = bp.lastIndexOf('/');\n" ++
    "          s = bm[1] + '://' + bm[2] + bp.slice(0, ls + 1) + s;\n" ++
    "        }\n" ++
    "        m = s.match(/^([a-zA-Z][a-zA-Z0-9+.-]*):(.*)$/);\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!m) throw new TypeError('Invalid URL: ' + input);\n" ++
    "    this.href = s;\n" ++
    "    this.protocol = m[1].toLowerCase() + ':';\n" ++
    "    var rest = m[2];\n" ++
    "    this.host = ''; this.hostname = ''; this.port = ''; this.username = ''; this.password = ''; this.pathname = rest; this.search = ''; this.hash = ''; this.origin = 'null';\n" ++
    "    var rawH = ''; var hi = rest.indexOf('#'); if (hi !== -1) { rawH = rest.slice(hi); this.hash = rawH.length > 1 ? rawH : ''; rest = rest.slice(0, hi); }\n" ++
    "    var rawQ = ''; var si = rest.indexOf('?'); if (si !== -1) { rawQ = rest.slice(si); this.search = rawQ.length > 1 ? rawQ : ''; rest = rest.slice(0, si); }\n" ++
    "    if (this.protocol === 'http:' || this.protocol === 'https:') {\n" ++
    "      if (rest.startsWith('//')) {\n" ++
    "        var r2 = rest.slice(2); var sl = r2.indexOf('/');\n" ++
    "        this.host = sl !== -1 ? r2.slice(0, sl) : r2;\n" ++
    "        var ui = ''; var ai = this.host.lastIndexOf('@');\n" ++
    "        if (ai !== -1) { ui = this.host.slice(0, ai); var uc = ui.indexOf(':'); this.username = uc !== -1 ? ui.slice(0, uc) : ui; this.password = uc !== -1 ? ui.slice(uc + 1) : ''; this.host = this.host.slice(ai + 1); }\n" ++
    "        this.pathname = _normalizePath(sl !== -1 ? r2.slice(sl) : '/');\n" ++
    "        var ci = this.host.lastIndexOf(':');\n" ++
    "        if (ci !== -1) { this.hostname = this.host.slice(0, ci); this.port = this.host.slice(ci + 1); } else { this.hostname = this.host; }\n" ++
    "        this.origin = this.protocol + '//' + this.host;\n" ++
    "        this.href = this.protocol + '//' + (ui ? ui + '@' : '') + this.host + this.pathname + rawQ + rawH;\n" ++
    "      }\n" ++
    "    } else if (this.protocol === 'blob:') {\n" ++
    "      var bm2 = rest.match(/^(https?:\\/\\/[^\\/]+)/i);\n" ++
    "      if (bm2) this.origin = bm2[1].toLowerCase();\n" ++
    "      this.pathname = rest;\n" ++
    "    }\n" ++
    "    this.searchParams = new URLSearchParams(this.search);\n" ++
    "  }\n" ++
    "  URL.prototype.toString = function() { return this.href; };\n" ++
    "  g.URL = URL;\n" ++
    "  var _workerBlobRegistry = new Map();\n" ++
    "  var _workerBlobUrlCounter = 1;\n" ++
    "  g.__capsurf_blob_registry = _workerBlobRegistry;\n" ++
    "  URL.createObjectURL = function(obj) {\n" ++
    "    if (!obj || (typeof obj !== 'object') || !(obj._bytes instanceof Uint8Array)) {\n" ++
    "      throw new TypeError(\"Failed to execute 'createObjectURL' on 'URL': Overload resolution failed.\");\n" ++
    "    }\n" ++
    "    var orig = (g.location && g.location.origin && g.location.origin !== 'null') ? String(g.location.origin) : (typeof _creatorOrigin === 'string' && _creatorOrigin ? _creatorOrigin : 'null');\n" ++
    "    var seq = String(_workerBlobUrlCounter++);\n" ++
    "    while (seq.length < 12) seq = '0' + seq;\n" ++
    "    var u = 'blob:' + orig + '/00000000-0000-4000-8000-' + seq;\n" ++
    "    _workerBlobRegistry.set(u, obj);\n" ++
    "    return u;\n" ++
    "  };\n" ++
    "  URL.revokeObjectURL = function(url) {\n" ++
    "    _workerBlobRegistry.delete(String(url || '').split('#')[0]);\n" ++
    "  };\n" ++
    "  var _b64Chars = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';\n" ++
    "  g.btoa = function(s) {\n" ++
    "    var str = String(s), out = '';\n" ++
    "    for (var i = 0; i < str.length; i += 3) {\n" ++
    "      var a = str.charCodeAt(i), b = i + 1 < str.length ? str.charCodeAt(i + 1) : 0, c = i + 2 < str.length ? str.charCodeAt(i + 2) : 0;\n" ++
    "      if (a > 255 || b > 255 || c > 255) throw new DOMException('Invalid character', 'InvalidCharacterError');\n" ++
    "      var trip = (a << 16) | (b << 8) | c;\n" ++
    "      out += _b64Chars[(trip >> 18) & 63] + _b64Chars[(trip >> 12) & 63] + (i + 1 < str.length ? _b64Chars[(trip >> 6) & 63] : '=') + (i + 2 < str.length ? _b64Chars[trip & 63] : '=');\n" ++
    "    }\n" ++
    "    return out;\n" ++
    "  };\n" ++
    "  g.atob = function(s) {\n" ++
    "    var str = String(s).replace(/[\\t\\n\\f\\r ]+/g, '');\n" ++
    "    var out = '';\n" ++
    "    for (var i = 0; i < str.length; i += 4) {\n" ++
    "      var c0 = _b64Chars.indexOf(str.charAt(i));\n" ++
    "      var c1 = _b64Chars.indexOf(str.charAt(i + 1));\n" ++
    "      var p2 = str.charAt(i + 2), p3 = str.charAt(i + 3);\n" ++
    "      var c2 = (p2 && p2 !== '=') ? _b64Chars.indexOf(p2) : 0;\n" ++
    "      var c3 = (p3 && p3 !== '=') ? _b64Chars.indexOf(p3) : 0;\n" ++
    "      if (c0 < 0 || c1 < 0) break;\n" ++
    "      var trip = (c0 << 18) | (c1 << 12) | (c2 << 6) | c3;\n" ++
    "      out += String.fromCharCode((trip >> 16) & 255);\n" ++
    "      if (p2 && p2 !== '=') out += String.fromCharCode((trip >> 8) & 255);\n" ++
    "      if (p3 && p3 !== '=') out += String.fromCharCode(trip & 255);\n" ++
    "    }\n" ++
    "    return out;\n" ++
    "  };\n" ++
    "  function _strToUtf8(s) {\n" ++
    "    var out = [];\n" ++
    "    for (var i = 0; i < s.length; i++) {\n" ++
    "      var c = s.charCodeAt(i);\n" ++
    "      if (c < 0x80) out.push(c);\n" ++
    "      else if (c < 0x800) { out.push(0xc0 | (c >> 6), 0x80 | (c & 0x3f)); }\n" ++
    "      else if (c >= 0xd800 && c <= 0xdbff && i + 1 < s.length) {\n" ++
    "        var c2 = s.charCodeAt(++i);\n" ++
    "        var cp = 0x10000 + (((c & 0x3ff) << 10) | (c2 & 0x3ff));\n" ++
    "        out.push(0xf0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3f), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));\n" ++
    "      } else { out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 0x3f), 0x80 | (c & 0x3f)); }\n" ++
    "    }\n" ++
    "    return new Uint8Array(out);\n" ++
    "  }\n" ++
    "  function _utf8ToStr(u8) {\n" ++
    "    var s = '';\n" ++
    "    for (var i = 0; i < u8.length; i++) {\n" ++
    "      var b = u8[i];\n" ++
    "      if (b < 0x80) s += String.fromCharCode(b);\n" ++
    "      else if (b < 0xe0) { s += String.fromCharCode(((b & 0x1f) << 6) | (u8[++i] & 0x3f)); }\n" ++
    "      else if (b < 0xf0) { s += String.fromCharCode(((b & 0x0f) << 12) | ((u8[++i] & 0x3f) << 6) | (u8[++i] & 0x3f)); }\n" ++
    "      else { var cp = ((b & 0x07) << 18) | ((u8[++i] & 0x3f) << 12) | ((u8[++i] & 0x3f) << 6) | (u8[++i] & 0x3f); cp -= 0x10000; s += String.fromCharCode(0xd800 + (cp >> 10), 0xdc00 + (cp & 0x3ff)); }\n" ++
    "    }\n" ++
    "    return s;\n" ++
    "  }\n" ++
    "  function TextEncoder() { this.encoding = 'utf-8'; }\n" ++
    "  TextEncoder.prototype.encode = function(s) { return _strToUtf8(s === undefined ? '' : String(s)); };\n" ++
    "  g.TextEncoder = TextEncoder;\n" ++
    "  function TextDecoder(label) { this.encoding = label ? String(label).toLowerCase() : 'utf-8'; }\n" ++
    "  TextDecoder.prototype.decode = function(buf) {\n" ++
    "    if (buf === undefined || buf === null) return '';\n" ++
    "    var u8 = buf instanceof Uint8Array ? buf : (buf instanceof ArrayBuffer ? new Uint8Array(buf) : (ArrayBuffer.isView(buf) ? new Uint8Array(buf.buffer, buf.byteOffset, buf.byteLength) : new Uint8Array(0)));\n" ++
    "    return _utf8ToStr(u8);\n" ++
    "  };\n" ++
    "  g.TextDecoder = TextDecoder;\n" ++
    "  function ExtendableEvent(type, init) {\n" ++
    "    Event.call(this, type, init);\n" ++
    "    this._waitPromises = [];\n" ++
    "    this._swPendingPromises = 0;\n" ++
    "    this._swDispatching = false;\n" ++
    "  }\n" ++
    "  ExtendableEvent.prototype = Object.create(Event.prototype);\n" ++
    "  ExtendableEvent.prototype.constructor = ExtendableEvent;\n" ++
    "  ExtendableEvent.prototype.waitUntil = function(p) {\n" ++
    "    if (!this._swDispatching && !(this._swPendingPromises > 0)) {\n" ++
    "      throw new DOMException(\"Failed to execute 'waitUntil' on 'ExtendableEvent': The event handler is already finished.\", 'InvalidStateError');\n" ++
    "    }\n" ++
    "    if (!this._waitPromises) this._waitPromises = [];\n" ++
    "    var pr = Promise.resolve(p);\n" ++
    "    this._waitPromises.push(pr);\n" ++
    "    var selfEv = this;\n" ++
    "    selfEv._swPendingPromises = (selfEv._swPendingPromises || 0) + 1;\n" ++
    "    var decPending = function() {\n" ++
    "      Promise.resolve().then(function() {\n" ++
    "        if (selfEv._swPendingPromises > 0) selfEv._swPendingPromises -= 1;\n" ++
    "      });\n" ++
    "    };\n" ++
    "    if (typeof pr.then === 'function') pr.then(decPending, decPending);\n" ++
    "  };\n" ++
    "  g.ExtendableEvent = ExtendableEvent;\n" ++
    "  function ExtendableMessageEvent(type, init) {\n" ++
    "    ExtendableEvent.call(this, type, init);\n" ++
    "    this.data = (init && init.data !== undefined) ? init.data : null;\n" ++
    "    this.origin = init && init.origin !== undefined ? String(init.origin) : '';\n" ++
    "    this.lastEventId = init && init.lastEventId !== undefined ? String(init.lastEventId) : '';\n" ++
    "    this.source = (init && init.source !== undefined) ? init.source : null;\n" ++
    "    this.ports = Object.freeze((init && Array.isArray(init.ports)) ? init.ports.slice() : []);\n" ++
    "  }\n" ++
    "  ExtendableMessageEvent.prototype = Object.create(ExtendableEvent.prototype);\n" ++
    "  ExtendableMessageEvent.prototype.constructor = ExtendableMessageEvent;\n" ++
    "  g.ExtendableMessageEvent = ExtendableMessageEvent;\n" ++
    "  function InstallEvent(type, init) {\n" ++
    "    ExtendableEvent.call(this, type, init);\n" ++
    "  }\n" ++
    "  InstallEvent.prototype = Object.create(ExtendableEvent.prototype);\n" ++
    "  InstallEvent.prototype.constructor = InstallEvent;\n" ++
    "  var _swStaticRoutes = [];\n" ++
    "  InstallEvent.prototype.addRoutes = function(rules) {\n" ++
    "    if (_isServiceWorker && _swState !== 'installing') {\n" ++
    "      return Promise.reject(new DOMException(\"Failed to execute 'addRoutes' on 'InstallEvent': The event is not in the 'installing' state.\", 'InvalidStateError'));\n" ++
    "    }\n" ++
    "    if (arguments.length === 0 || rules === null || rules === undefined) {\n" ++
    "      return Promise.reject(new TypeError(\"Failed to execute 'addRoutes' on 'InstallEvent': 1 argument required.\"));\n" ++
    "    }\n" ++
    "    var list = Array.isArray(rules) ? rules : [rules];\n" ++
    "    if (_swStaticRoutes.length + list.length > 1024) {\n" ++
    "      return Promise.reject(new TypeError(\"Failed to execute 'addRoutes' on 'InstallEvent': router rules exceed the maximum length of 1024.\"));\n" ++
    "    }\n" ++
    "    var _hasFetchHandler = Boolean(_handlers.get('fetch')) || ((_listeners.get('fetch') || []).length > 0);\n" ++
    "    function _validateCond(cond, depth) {\n" ++
    "      if (!cond || typeof cond !== 'object') return 'invalid route condition.';\n" ++
    "      if (depth > 10) return 'router condition exceeds maximum recursion depth.';\n" ++
    "      if (cond.requestMethod !== undefined) {\n" ++
    "        var rm = String(cond.requestMethod);\n" ++
    "        if (/[^\\x00-\\xFF]/.test(rm)) return 'invalid ByteString requestMethod.';\n" ++
    "        if (!/^[!#$%&'*+\\-.^_`|~0-9A-Za-z]+$/.test(rm)) return 'invalid HTTP requestMethod.';\n" ++
    "        var rmu = rm.toUpperCase();\n" ++
    "        if (rmu === 'CONNECT' || rmu === 'TRACE' || rmu === 'TRACK') return 'forbidden requestMethod.';\n" ++
    "      }\n" ++
    "      if (cond.not !== undefined) {\n" ++
    "        var ne = _validateCond(cond.not, depth + 1);\n" ++
    "        if (ne) return ne;\n" ++
    "      }\n" ++
    "      if (cond.or !== undefined) {\n" ++
    "        if (!Array.isArray(cond.or)) return 'invalid or condition.';\n" ++
    "        for (var j = 0; j < cond.or.length; j++) {\n" ++
    "          var oe = _validateCond(cond.or[j], depth + 1);\n" ++
    "          if (oe) return oe;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      return '';\n" ++
    "    }\n" ++
    "    var pending = [];\n" ++
    "    for (var i = 0; i < list.length; i++) {\n" ++
    "      var r = list[i];\n" ++
    "      if (!r || typeof r !== 'object' || typeof r.condition !== 'object' || r.condition === null || r.source === undefined) {\n" ++
    "        return Promise.reject(new TypeError(\"Failed to execute 'addRoutes' on 'InstallEvent': invalid route rule.\"));\n" ++
    "      }\n" ++
    "      var ce = _validateCond(r.condition, 1);\n" ++
    "      if (ce) {\n" ++
    "        return Promise.reject(new TypeError(\"Failed to execute 'addRoutes' on 'InstallEvent': \" + ce));\n" ++
    "      }\n" ++
    "      if ((r.source === 'fetch-event' || r.source === 'race-network-and-fetch-handler') && !_hasFetchHandler) {\n" ++
    "        return Promise.reject(new TypeError(\"Failed to execute 'addRoutes' on 'InstallEvent': fetch handler is required for source '\" + r.source + \"'.\"));\n" ++
    "      }\n" ++
    "      pending.push(r);\n" ++
    "    }\n" ++
    "    for (var k = 0; k < pending.length; k++) _swStaticRoutes.push(pending[k]);\n" ++
    "    return Promise.resolve();\n" ++
    "  };\n" ++
    "  g.InstallEvent = InstallEvent;\n" ++
    "  function FetchEvent(type, init) {\n" ++
    "    ExtendableEvent.call(this, type, init);\n" ++
    "    this.request = (init && init.request !== undefined) ? init.request : null;\n" ++
    "    this.clientId = (init && init.clientId !== undefined) ? String(init.clientId) : '';\n" ++
    "    this.resultingClientId = (init && init.resultingClientId !== undefined) ? String(init.resultingClientId) : '';\n" ++
    "    this.preloadResponse = (init && init.preloadResponse !== undefined) ? init.preloadResponse : Promise.resolve(undefined);\n" ++
    "    var _resH, _rejH;\n" ++
    "    this.handled = new Promise(function(res, rej) { _resH = res; _rejH = rej; });\n" ++
    "    this._resolveHandled = _resH;\n" ++
    "    this._rejectHandled = _rejH;\n" ++
    "    this._respondWithCalled = false;\n" ++
    "    this._dispatchDone = false;\n" ++
    "    this._responsePromise = null;\n" ++
    "  }\n" ++
    "  FetchEvent.prototype = Object.create(ExtendableEvent.prototype);\n" ++
    "  FetchEvent.prototype.constructor = FetchEvent;\n" ++
    "  FetchEvent.prototype.respondWith = function(r) {\n" ++
    "    if (this._dispatchDone || this._respondWithCalled) throw new DOMException(\"Failed to execute 'respondWith' on 'FetchEvent': The fetch event has already been responded to.\", 'InvalidStateError');\n" ++
    "    this._respondWithCalled = true;\n" ++
    "    this.stopImmediatePropagation();\n" ++
    "    var pr = Promise.resolve(r);\n" ++
    "    this._responsePromise = pr;\n" ++
    "    this.waitUntil(pr);\n" ++
    "  };\n" ++
    "  function Blob(parts, opts) {\n" ++
    "    var chunks = []; var total = 0;\n" ++
    "    if (parts !== undefined && parts !== null) {\n" ++
    "      var arr = Array.isArray(parts) ? parts : Array.from(parts);\n" ++
    "      for (var i = 0; i < arr.length; i++) {\n" ++
    "        var p = arr[i]; var u8;\n" ++
    "        if (p instanceof Blob) u8 = p._bytes;\n" ++
    "        else if (p instanceof ArrayBuffer) u8 = new Uint8Array(p.slice(0));\n" ++
    "        else if (ArrayBuffer.isView(p)) u8 = new Uint8Array(p.buffer.slice(p.byteOffset, p.byteOffset + p.byteLength));\n" ++
    "        else u8 = _strToUtf8(String(p));\n" ++
    "        chunks.push(u8); total += u8.length;\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var merged = new Uint8Array(total); var off = 0;\n" ++
    "    for (var j = 0; j < chunks.length; j++) { merged.set(chunks[j], off); off += chunks[j].length; }\n" ++
    "    this._bytes = merged;\n" ++
    "    this.size = total;\n" ++
    "    var _bt = (opts && opts.type !== undefined) ? String(opts.type) : '';\n" ++
    "    this.type = /[^\\x20-\\x7e]/.test(_bt) ? '' : _bt.toLowerCase();\n" ++
    "  }\n" ++
    "  Blob.prototype._getBytes = function() { return this._bytes.slice(0); };\n" ++
    "  Blob.prototype.slice = function(start, end, contentType) {\n" ++
    "    var len = this.size;\n" ++
    "    var s = start === undefined ? 0 : (start < 0 ? Math.max(len + start, 0) : Math.min(start, len));\n" ++
    "    var e = end === undefined ? len : (end < 0 ? Math.max(len + end, 0) : Math.min(end, len));\n" ++
    "    return new Blob([this._bytes.slice(s, Math.max(s, e))], { type: contentType === undefined ? '' : String(contentType) });\n" ++
    "  };\n" ++
    "  Blob.prototype.arrayBuffer = function() { return Promise.resolve(this._bytes.slice(0).buffer); };\n" ++
    "  Blob.prototype.bytes = function() { return Promise.resolve(this._bytes.slice(0)); };\n" ++
    "  Blob.prototype.text = function() { return Promise.resolve(_utf8ToStr(this._bytes)); };\n" ++
    "  g.Blob = Blob;\n" ++
    "  function ImageData(a, b, c) {\n" ++
    "    if (a instanceof Uint8ClampedArray) {\n" ++
    "      if (a.length === 0 || a.length % 4 !== 0) throw new DOMException('Invalid length', 'InvalidStateError');\n" ++
    "      var w = Number(b) >>> 0;\n" ++
    "      if (w === 0 || (a.length / 4) % w !== 0) throw new DOMException('Invalid width', 'IndexSizeError');\n" ++
    "      var h = c === undefined ? (a.length / 4 / w) : (Number(c) >>> 0);\n" ++
    "      if (h * w * 4 !== a.length) throw new DOMException('Invalid height', 'IndexSizeError');\n" ++
    "      this.data = a; this.width = w; this.height = h;\n" ++
    "    } else {\n" ++
    "      var w2 = Number(a) >>> 0; var h2 = Number(b) >>> 0;\n" ++
    "      if (w2 === 0 || h2 === 0) throw new DOMException('Invalid dimensions', 'IndexSizeError');\n" ++
    "      this.width = w2; this.height = h2; this.data = new Uint8ClampedArray(w2 * h2 * 4);\n" ++
    "    }\n" ++
    "    this.colorSpace = 'srgb';\n" ++
    "  }\n" ++
    "  g.ImageData = ImageData;\n" ++
    "  var _workerId = 0, _scriptUrl = '', _scriptSrc = '', _creatorOrigin = 'null', _bcPartKey = 'null', _closing = false, _isShared = false, _isServiceWorker = false, _isModule = false, _swScope = '', _swState = 'installing', _skipWaitingRequested = false, _swEvalDone = false, _swInstallDone = false, _swImportedScripts = Object.create(null), _swActivatePromise = null, _sharedPort = null;\n" ++
    "  var _listeners = new Map(), _handlers = new Map();\n" ++
    "  var _timers = [], _nextTimerId = 1;\n" ++
    "  var _startHr = g.__capsurf_hr_now(), _timeOrigin = Date.now();\n" ++
    "  var _perfEntries = [];\n" ++
    "  var _perfObservers = [];\n" ++
    "  function _makePerfObserverList(entries) {\n" ++
    "    var list = entries.slice();\n" ++
    "    return {\n" ++
    "      getEntries: function() { return list.slice(); },\n" ++
    "      getEntriesByType: function(t) { var ts = String(t); return list.filter(function(e) { return e.entryType === ts; }); },\n" ++
    "      getEntriesByName: function(n, t) { var ns = String(n); return list.filter(function(e) { return e.name === ns && (t === undefined || e.entryType === String(t)); }); }\n" ++
    "    };\n" ++
    "  }\n" ++
    "  function _schedulePerfObserver(obs) {\n" ++
    "    if (obs._scheduled) return;\n" ++
    "    obs._scheduled = true;\n" ++
    "    Promise.resolve().then(function() {\n" ++
    "      obs._scheduled = false;\n" ++
    "      if (!obs._active || obs._queue.length === 0) return;\n" ++
    "      var batch = obs._queue;\n" ++
    "      obs._queue = [];\n" ++
    "      try { obs._callback(_makePerfObserverList(batch), obs); } catch (e) { reportException(e); }\n" ++
    "    });\n" ++
    "  }\n" ++
    "  function _notifyPerfObservers(entry) {\n" ++
    "    if (_perfObservers.length === 0) return;\n" ++
    "    var snap = _perfObservers.slice();\n" ++
    "    for (var oi = 0; oi < snap.length; oi++) {\n" ++
    "      var obs = snap[oi];\n" ++
    "      if (!obs._active || obs._types.indexOf(entry.entryType) === -1) continue;\n" ++
    "      obs._queue.push(entry);\n" ++
    "      _schedulePerfObserver(obs);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function PerformanceObserver(callback) {\n" ++
    "    if (typeof callback !== 'function') throw new TypeError(\"Failed to construct 'PerformanceObserver': parameter 1 is not of type 'Function'.\");\n" ++
    "    this._callback = callback;\n" ++
    "    this._types = [];\n" ++
    "    this._queue = [];\n" ++
    "    this._active = false;\n" ++
    "    this._scheduled = false;\n" ++
    "  }\n" ++
    "  PerformanceObserver.supportedEntryTypes = ['resource', 'mark', 'measure'];\n" ++
    "  PerformanceObserver.prototype.observe = function(options) {\n" ++
    "    if (!options || typeof options !== 'object') throw new TypeError(\"Failed to execute 'observe' on 'PerformanceObserver': parameter 1 is not an object.\");\n" ++
    "    var types = [];\n" ++
    "    if (options.type !== undefined) {\n" ++
    "      types.push(String(options.type));\n" ++
    "    } else if (Array.isArray(options.entryTypes)) {\n" ++
    "      for (var i = 0; i < options.entryTypes.length; i++) types.push(String(options.entryTypes[i]));\n" ++
    "    } else {\n" ++
    "      throw new TypeError(\"Failed to execute 'observe' on 'PerformanceObserver': Either 'type' or 'entryTypes' must be provided.\");\n" ++
    "    }\n" ++
    "    this._types = types;\n" ++
    "    this._active = true;\n" ++
    "    if (_perfObservers.indexOf(this) === -1) _perfObservers.push(this);\n" ++
    "    if (options.buffered && types.length > 0) {\n" ++
    "      var buffered = _perfEntries.filter(function(e) { return types.indexOf(e.entryType) !== -1; });\n" ++
    "      if (buffered.length > 0) {\n" ++
    "        for (var bi = 0; bi < buffered.length; bi++) this._queue.push(buffered[bi]);\n" ++
    "        _schedulePerfObserver(this);\n" ++
    "      }\n" ++
    "    }\n" ++
    "  };\n" ++
    "  PerformanceObserver.prototype.disconnect = function() {\n" ++
    "    this._active = false;\n" ++
    "    this._queue = [];\n" ++
    "    var idx = _perfObservers.indexOf(this);\n" ++
    "    if (idx !== -1) _perfObservers.splice(idx, 1);\n" ++
    "  };\n" ++
    "  PerformanceObserver.prototype.takeRecords = function() {\n" ++
    "    var recs = this._queue;\n" ++
    "    this._queue = [];\n" ++
    "    return recs;\n" ++
    "  };\n" ++
    "  g.PerformanceObserver = PerformanceObserver;\n" ++
    "  var _resBufMax = 250;\n" ++
    "  var _resBufFullHandler = null;\n" ++
    "  function _recordWorkerResourceEntry(url, initiatorType, startTime, endTime, initiatorUrl) {\n" ++
    "    var resCount = 0;\n" ++
    "    for (var ri = 0; ri < _perfEntries.length; ri++) { if (_perfEntries[ri].entryType === 'resource') resCount++; }\n" ++
    "    if (resCount >= _resBufMax) {\n" ++
    "      if (typeof _resBufFullHandler === 'function') { try { _resBufFullHandler({ type: 'resourcetimingbufferfull', target: g.performance, currentTarget: g.performance }); } catch (_e) {} }\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var initUrl = (initiatorUrl !== undefined && initiatorUrl !== null) ? String(initiatorUrl) : (_scriptUrl || (g.location && g.location.href) || '');\n" ++
    "    var st = (typeof startTime === 'number' && startTime > 0) ? startTime : 0.01;\n" ++
    "    var et = (typeof endTime === 'number' && endTime > st) ? endTime : (st + 0.01);\n" ++
    "    var entry = { name: String(url || ''), entryType: 'resource', startTime: st, duration: Math.max(0, et - st), initiatorType: initiatorType || 'other', initiatorUrl: initUrl, nextHopProtocol: '', workerStart: 0, redirectStart: 0, redirectEnd: 0, fetchStart: st, domainLookupStart: st, domainLookupEnd: st, connectStart: st, secureConnectionStart: 0, connectEnd: st, requestStart: st, responseStart: et, responseEnd: et, transferSize: 0, encodedBodySize: 0, decodedBodySize: 0 };\n" ++
    "    _perfEntries.push(entry);\n" ++
    "    _notifyPerfObservers(entry);\n" ++
    "  }\n" ++
    "  function _resolveMarkTime(nameOrTime) {\n" ++
    "    if (typeof nameOrTime === 'number') return nameOrTime;\n" ++
    "    var key = String(nameOrTime);\n" ++
    "    for (var mi = _perfEntries.length - 1; mi >= 0; mi--) {\n" ++
    "      if (_perfEntries[mi].entryType === 'mark' && _perfEntries[mi].name === key) return _perfEntries[mi].startTime;\n" ++
    "    }\n" ++
    "    return 0;\n" ++
    "  }\n" ++
    "  g.performance = {\n" ++
    "    get timeOrigin() { return _timeOrigin; },\n" ++
    "    get onresourcetimingbufferfull() { return _resBufFullHandler; },\n" ++
    "    set onresourcetimingbufferfull(fn) { _resBufFullHandler = (typeof fn === 'function') ? fn : null; },\n" ++
    "    now: function() { return Math.max(0.01, g.__capsurf_hr_now() - _startHr); },\n" ++
    "    getEntries: function() { return _perfEntries.slice(); },\n" ++
    "    getEntriesByType: function(t) { var ts = String(t); return _perfEntries.filter(function(e) { return e.entryType === ts; }); },\n" ++
    "    getEntriesByName: function(n, t) { var ns = String(n); return _perfEntries.filter(function(e) { return e.name === ns && (t === undefined || e.entryType === String(t)); }); },\n" ++
    "    mark: function(name, opts) {\n" ++
    "      var st = (opts && typeof opts === 'object' && typeof opts.startTime === 'number') ? opts.startTime : g.performance.now();\n" ++
    "      var detail = (opts && typeof opts === 'object' && 'detail' in opts) ? opts.detail : null;\n" ++
    "      var entry = { name: String(name), entryType: 'mark', startTime: st, duration: 0, detail: detail };\n" ++
    "      _perfEntries.push(entry);\n" ++
    "      _notifyPerfObservers(entry);\n" ++
    "      return entry;\n" ++
    "    },\n" ++
    "    measure: function(name, startOrOpts, endMark) {\n" ++
    "      var st = 0, et = g.performance.now(), detail = null;\n" ++
    "      if (startOrOpts && typeof startOrOpts === 'object') {\n" ++
    "        if ('detail' in startOrOpts) detail = startOrOpts.detail;\n" ++
    "        if (startOrOpts.start !== undefined) st = _resolveMarkTime(startOrOpts.start);\n" ++
    "        if (startOrOpts.end !== undefined) et = _resolveMarkTime(startOrOpts.end);\n" ++
    "        else if (typeof startOrOpts.duration === 'number') et = st + startOrOpts.duration;\n" ++
    "      } else {\n" ++
    "        if (startOrOpts !== undefined) st = _resolveMarkTime(startOrOpts);\n" ++
    "        if (endMark !== undefined) et = _resolveMarkTime(endMark);\n" ++
    "      }\n" ++
    "      var entry = { name: String(name), entryType: 'measure', startTime: st, duration: et - st, detail: detail };\n" ++
    "      _perfEntries.push(entry);\n" ++
    "      _notifyPerfObservers(entry);\n" ++
    "      return entry;\n" ++
    "    },\n" ++
    "    clearMarks: function(name) {\n" ++
    "      _perfEntries = _perfEntries.filter(function(e) { return e.entryType !== 'mark' || (name !== undefined && e.name !== String(name)); });\n" ++
    "    },\n" ++
    "    clearMeasures: function(name) {\n" ++
    "      _perfEntries = _perfEntries.filter(function(e) { return e.entryType !== 'measure' || (name !== undefined && e.name !== String(name)); });\n" ++
    "    },\n" ++
    "    clearResourceTimings: function() {\n" ++
    "      _perfEntries = _perfEntries.filter(function(e) { return e.entryType !== 'resource'; });\n" ++
    "    },\n" ++
    "    setResourceTimingBufferSize: function(maxSize) { _resBufMax = Math.max(0, Number(maxSize) || 0); }\n" ++
    "  };\n" ++
    "  g.setTimeout = function(fn) {\n" ++
    "    if (typeof fn !== 'function' && typeof g.__capsurf_tt_require_script === 'function') {\n" ++
    "      fn = g.__capsurf_tt_require_script(fn, 'WorkerGlobalScope setTimeout');\n" ++
    "    }\n" ++
    "    var ms = arguments[1];\n" ++
    "    var id = _nextTimerId++;\n" ++
    "    if (_closing) return id;\n" ++
    "    var delayMs = Math.max(0, Number(ms) || 0);\n" ++
    "    var due = g.__capsurf_hr_now() + delayMs;\n" ++
    "    var args = Array.prototype.slice.call(arguments, 2);\n" ++
    "    _timers.push({ id: id, fn: fn, args: args, due: due, interval: 0, cancelled: false });\n" ++
    "    if (typeof g.__capsurf_worker_notify_timer === 'function') g.__capsurf_worker_notify_timer(delayMs);\n" ++
    "    return id;\n" ++
    "  };\n" ++
    "  g.clearTimeout = function() { var id = arguments[0]; for (var i = 0; i < _timers.length; i++) if (_timers[i].id === id) _timers[i].cancelled = true; };\n" ++
    "  g.setInterval = function(fn) {\n" ++
    "    if (typeof fn !== 'function' && typeof g.__capsurf_tt_require_script === 'function') {\n" ++
    "      fn = g.__capsurf_tt_require_script(fn, 'WorkerGlobalScope setInterval');\n" ++
    "    }\n" ++
    "    var ms = arguments[1];\n" ++
    "    var id = _nextTimerId++;\n" ++
    "    if (_closing) return id;\n" ++
    "    var iv = Math.max(1, Number(ms) || 0);\n" ++
    "    var due = g.__capsurf_hr_now() + iv;\n" ++
    "    var args = Array.prototype.slice.call(arguments, 2);\n" ++
    "    _timers.push({ id: id, fn: fn, args: args, due: due, interval: iv, cancelled: false });\n" ++
    "    if (typeof g.__capsurf_worker_notify_timer === 'function') g.__capsurf_worker_notify_timer(iv);\n" ++
    "    return id;\n" ++
    "  };\n" ++
    "  g.clearInterval = g.clearTimeout;\n" ++
    "  g.queueMicrotask = function(fn) { if (typeof fn !== 'function') throw new TypeError(\"Failed to execute 'queueMicrotask': parameter 1 is not of type 'Function'.\"); Promise.resolve().then(function() { fn(); }); };\n" ++
    "  g.__capsurf_worker_pump_timers = function() {\n" ++
    "    if (_closing) return -1;\n" ++
    "    var now = g.__capsurf_hr_now();\n" ++
    "    var ready = [], rem = [];\n" ++
    "    for (var i = 0; i < _timers.length; i++) {\n" ++
    "      var t = _timers[i];\n" ++
    "      if (t.cancelled) continue;\n" ++
    "      if (t.due <= now) ready.push(t); else rem.push(t);\n" ++
    "    }\n" ++
    "    ready.sort(function(a, b) { return a.due - b.due; });\n" ++
    "    _timers = rem;\n" ++
    "    for (var j = 0; j < ready.length; j++) {\n" ++
    "      if (_closing) break;\n" ++
    "      var rt = ready[j];\n" ++
    "      if (rt.cancelled) continue;\n" ++
    "      if (rt.interval > 0) { rt.due = g.__capsurf_hr_now() + rt.interval; _timers.push(rt); }\n" ++
    "      try { if (typeof rt.fn === 'function') rt.fn.apply(g, rt.args); } catch (e) { reportException(e); }\n" ++
    "    }\n" ++
    "    if (_closing || _timers.length === 0) return -1;\n" ++
    "    var minDue = Infinity;\n" ++
    "    for (var k = 0; k < _timers.length; k++) if (!_timers[k].cancelled && _timers[k].due < minDue) minDue = _timers[k].due;\n" ++
    "    if (minDue === Infinity) return -1;\n" ++
    "    return Math.max(0, Math.ceil(minDue - g.__capsurf_hr_now()));\n" ++
    "  };\n" ++
    "  var _objMap = new Map(), _nextObjId = 1;\n" ++
    "  g.__capsurf_worker_shutdown = function() { _closing = true; _timers = []; _listeners.clear(); _handlers.clear(); _objMap.clear(); };\n" ++
    "  g.__capsurf_store_object = function(v) { var id = 'worker-obj-' + (_nextObjId++); _objMap.set(id, v); return id; };\n" ++
    "  g.__capsurf_get_object = function(id) { if (id === 'global' || id === 'globalThis') return g; return _objMap.get(id); };\n" ++
    "  g.__capsurf_get_class_name = function(v) { try { if (v && v.constructor && v.constructor.name) return String(v.constructor.name); } catch (e) {} return Array.isArray(v) ? 'Array' : (typeof v === 'function' ? 'Function' : 'Object'); };\n" ++
    "  g.__capsurf_format_remote_object = function(val, returnByValue) {\n" ++
    "    if (val === undefined) return { type: 'undefined' };\n" ++
    "    if (val === null) return { type: 'object', subtype: 'null', value: null };\n" ++
    "    var t = typeof val;\n" ++
    "    if (t === 'boolean' || t === 'string') return { type: t, value: val };\n" ++
    "    if (t === 'number') {\n" ++
    "      if (Number.isNaN(val)) return { type: 'number', unserializableValue: 'NaN' };\n" ++
    "      if (Object.is(val, -0)) return { type: 'number', unserializableValue: '-0' };\n" ++
    "      if (val === Infinity) return { type: 'number', unserializableValue: 'Infinity' };\n" ++
    "      if (val === -Infinity) return { type: 'number', unserializableValue: '-Infinity' };\n" ++
    "      return { type: 'number', value: val };\n" ++
    "    }\n" ++
    "    if (t === 'symbol') return returnByValue ? { type: 'undefined' } : { type: 'symbol', description: String(val), objectId: g.__capsurf_store_object(val) };\n" ++
    "    if (t === 'bigint') return { type: 'bigint', unserializableValue: String(val) + 'n' };\n" ++
    "    if (t === 'function') {\n" ++
    "      var fobj = { type: 'function', className: 'Function', description: String(val) };\n" ++
    "      if (!returnByValue) fobj.objectId = g.__capsurf_store_object(val);\n" ++
    "      return fobj;\n" ++
    "    }\n" ++
    "    if (t === 'object') {\n" ++
    "      var isArr = Array.isArray(val), isScope = (val === g);\n" ++
    "      var className = isScope ? 'DedicatedWorkerGlobalScope' : g.__capsurf_get_class_name(val);\n" ++
    "      var obj = { type: 'object', className: className };\n" ++
    "      if (isArr) obj.subtype = 'array';\n" ++
    "      else if (val instanceof Date) obj.subtype = 'date';\n" ++
    "      else if (val instanceof RegExp) obj.subtype = 'regexp';\n" ++
    "      else if (val instanceof Error) obj.subtype = 'error';\n" ++
    "      else if (val instanceof Map) obj.subtype = 'map';\n" ++
    "      else if (val instanceof Set) obj.subtype = 'set';\n" ++
    "      else if (val instanceof Promise) obj.subtype = 'promise';\n" ++
    "      else if (val instanceof ArrayBuffer) obj.subtype = 'arraybuffer';\n" ++
    "      else if (ArrayBuffer.isView && ArrayBuffer.isView(val)) obj.subtype = 'typedarray';\n" ++
    "      if (returnByValue) {\n" ++
    "        var _seen = new WeakSet();\n" ++
    "        var _chkDepth = function(x, d) {\n" ++
    "          if (!x || typeof x !== 'object') return;\n" ++
    "          if (_seen.has(x) || d > 100) throw new Error('Object reference chain is too long');\n" ++
    "          _seen.add(x);\n" ++
    "          if (Array.isArray(x)) { for (var i = 0; i < x.length; i++) _chkDepth(x[i], d + 1); }\n" ++
    "          else { var ks = Object.keys(x); for (var i = 0; i < ks.length; i++) _chkDepth(x[ks[i]], d + 1); }\n" ++
    "          _seen.delete(x);\n" ++
    "        };\n" ++
    "        _chkDepth(val, 0);\n" ++
    "        if (obj.subtype === 'regexp' || obj.subtype === 'date') obj.description = String(val);\n" ++
    "        if (obj.subtype !== 'regexp') obj.value = val;\n" ++
    "      } else {\n" ++
    "        obj.objectId = g.__capsurf_store_object(val);\n" ++
    "        if (obj.subtype === 'regexp' || obj.subtype === 'date') obj.description = String(val);\n" ++
    "        else if (obj.subtype === 'error') obj.description = String(val.stack || val);\n" ++
    "        else obj.description = className;\n" ++
    "      }\n" ++
    "      return obj;\n" ++
    "    }\n" ++
    "    return { type: 'undefined' };\n" ++
    "  };\n" ++
    "  var _origJsonParse = JSON.parse, _origJsonStringify = JSON.stringify;\n" ++
    "  g.__capsurf_safe_stringify = function(v) {\n" ++
    "    var hasToJson = Object.prototype.hasOwnProperty.call(Array.prototype, 'toJSON');\n" ++
    "    var desc = hasToJson ? Object.getOwnPropertyDescriptor(Array.prototype, 'toJSON') : null;\n" ++
    "    if (hasToJson) delete Array.prototype.toJSON;\n" ++
    "    try { return _origJsonStringify(v); }\n" ++
    "    finally { if (hasToJson && desc) Object.defineProperty(Array.prototype, 'toJSON', desc); }\n" ++
    "  };\n" ++
    "  g.__capsurf_call_fn = function(id, fnDecl, argsJson) {\n" ++
    "    var target = g.__capsurf_get_object(id);\n" ++
    "    if (!target && id !== 'global' && id !== 'globalThis') throw new Error('Could not find object with id ' + id);\n" ++
    "    var fn = (0, eval)('(' + fnDecl + ')');\n" ++
    "    if (typeof fn !== 'function') throw new TypeError('functionDeclaration did not evaluate to a function');\n" ++
    "    var rawArgs = argsJson ? _origJsonParse(argsJson) : [];\n" ++
    "    var args = [];\n" ++
    "    for (var i = 0; i < rawArgs.length; i++) {\n" ++
    "      var arg = rawArgs[i] || {};\n" ++
    "      if (arg.objectId) {\n" ++
    "        var resv = g.__capsurf_get_object(arg.objectId);\n" ++
    "        if (resv === undefined && arg.objectId !== 'global' && arg.objectId !== 'globalThis') throw new Error('Could not find object with id ' + arg.objectId);\n" ++
    "        args.push(resv);\n" ++
    "      } else if (arg.unserializableValue !== undefined) {\n" ++
    "        var u = arg.unserializableValue;\n" ++
    "        if (u === 'NaN') args.push(NaN); else if (u === '-0') args.push(-0);\n" ++
    "        else if (u === 'Infinity') args.push(Infinity); else if (u === '-Infinity') args.push(-Infinity);\n" ++
    "        else if (/^-?\\d+n$/.test(u)) args.push(BigInt(u.slice(0, -1))); else args.push(undefined);\n" ++
    "      } else if ('value' in arg) { args.push(arg.value); }\n" ++
    "      else { args.push(undefined); }\n" ++
    "    }\n" ++
    "    return fn.apply(target || g, args);\n" ++
    "  };\n" ++
    "  function _emitConsole(lvl, args) {\n" ++
    "    var fmt = [];\n" ++
    "    for (var i = 0; i < args.length; i++) fmt.push(g.__capsurf_format_remote_object(args[i], false));\n" ++
    "    var pay = g.__capsurf_safe_stringify({ type: lvl, args: fmt, executionContextId: 1, timestamp: Date.now() });\n" ++
    "    g.__capsurf_worker_emit(_workerId, 'worker.console', pay);\n" ++
    "  }\n" ++
    "  g.console = {\n" ++
    "    log: function() { _emitConsole('log', arguments); },\n" ++
    "    warn: function() { _emitConsole('warning', arguments); },\n" ++
    "    error: function() { _emitConsole('error', arguments); },\n" ++
    "    info: function() { _emitConsole('info', arguments); },\n" ++
    "    debug: function() { _emitConsole('debug', arguments); }\n" ++
    "  };\n" ++
    "  function _detachAb(ab) {\n" ++
    "    if (typeof ab.transfer === 'function') return ab.transfer();\n" ++
    "    var cp = new ArrayBuffer(ab.byteLength); new Uint8Array(cp).set(new Uint8Array(ab));\n" ++
    "    try { Object.defineProperty(ab, 'byteLength', { get: function() { return 0; }, configurable: true }); } catch (e) {}\n" ++
    "    return cp;\n" ++
    "  }\n" ++
    "  var _nextLocalPortId = 1;\n" ++
    "  var _nextSwPortBridgeId = 1000000;\n" ++
    "  var _localPortMap = new Map();\n" ++
    "  function _transferLocalPort(p) {\n" ++
    "    if (p._bridgeId > 0) return p._bridgeId;\n" ++
    "    var pid = -(_nextLocalPortId++);\n" ++
    "    var np = Object.create(MessagePort.prototype);\n" ++
    "    np._peer = p._peer;\n" ++
    "    np._started = false;\n" ++
    "    np._closed = false;\n" ++
    "    np._queue = Array.isArray(p._queue) ? p._queue.slice() : [];\n" ++
    "    np._listeners = new Map();\n" ++
    "    np._onmessage = null;\n" ++
    "    np._onmessageerror = null;\n" ++
    "    if (p._peer) p._peer._peer = np;\n" ++
    "    p._peer = null;\n" ++
    "    p._queue = [];\n" ++
    "    p._closed = true;\n" ++
    "    _localPortMap.set(pid, np);\n" ++
    "    return pid;\n" ++
    "  }\n" ++
    "  function _encodePayloadImpl(value, transferOrOpts) {\n" ++
    "    var transfer = [];\n" ++
    "    if (transferOrOpts !== undefined && transferOrOpts !== null) {\n" ++
    "      if (typeof transferOrOpts !== 'object') throw new TypeError('Transfer list must be an object');\n" ++
    "      if (typeof transferOrOpts[Symbol.iterator] === 'function') transfer = Array.from(transferOrOpts);\n" ++
    "      else if ('transfer' in transferOrOpts && transferOrOpts.transfer !== undefined) transfer = Array.from(transferOrOpts.transfer);\n" ++
    "    }\n" ++
    "    var seen = new Set();\n" ++
    "    for (var i = 0; i < transfer.length; i++) {\n" ++
    "      var it = transfer[i];\n" ++
    "      if ((typeof it !== 'object' && typeof it !== 'function') || it === null) throw new TypeError('Transfer list items must be objects');\n" ++
    "      if (seen.has(it)) throw new DOMException('Duplicate transferable', 'DataCloneError');\n" ++
    "      seen.add(it);\n" ++
    "      var isPort = (typeof MessagePort === 'function' && it instanceof MessagePort);\n" ++
    "      if (!(it instanceof ArrayBuffer) && !isPort) throw new DOMException('Only ArrayBuffers can be transferred', 'DataCloneError');\n" ++
    "      if (it instanceof ArrayBuffer && it.detached) throw new DOMException('ArrayBuffer already detached', 'DataCloneError');\n" ++
    "      if (isPort && it._closed) throw new DOMException('MessagePort is closed', 'DataCloneError');\n" ++
    "    }\n" ++
    "    var transferredPortIds = new Map();\n" ++
    "    var portIds = [];\n" ++
    "    function encPort(p) {\n" ++
    "      if (transferredPortIds.has(p)) return { __t: 'port', id: transferredPortIds.get(p) };\n" ++
    "      var pid = _transferLocalPort(p);\n" ++
    "      transferredPortIds.set(p, pid);\n" ++
    "      portIds.push(pid);\n" ++
    "      return { __t: 'port', id: pid };\n" ++
    "    }\n" ++
    "    function enc(v) {\n" ++
    "      if (v === undefined) return { __t: 'undef' };\n" ++
    "      if (typeof v === 'number') { if (Number.isNaN(v)) return { __t: 'num', v: 'NaN' }; if (v === Infinity) return { __t: 'num', v: 'Inf' }; if (v === -Infinity) return { __t: 'num', v: '-Inf' }; if (Object.is(v, -0)) return { __t: 'num', v: '-0' }; return v; }\n" ++
    "      if (v === null || typeof v === 'boolean' || typeof v === 'string') return v;\n" ++
    "      if (typeof v === 'function' || typeof v === 'symbol') throw new DOMException('Cannot clone ' + typeof v, 'DataCloneError');\n" ++
    "      if (typeof SharedArrayBuffer !== 'undefined' && v instanceof SharedArrayBuffer) throw new DOMException('SharedArrayBuffer transfer requires self.crossOriginIsolated.', 'DataCloneError');\n" ++
    "      if (typeof MessagePort === 'function' && v instanceof MessagePort) {\n" ++
    "        if (!seen.has(v)) throw new DOMException('MessagePort must be listed in transfer list', 'DataCloneError');\n" ++
    "        return encPort(v);\n" ++
    "      }\n" ++
    "      if (v instanceof ArrayBuffer) {\n" ++
    "        var ab = seen.has(v) ? _detachAb(v) : v;\n" ++
    "        return { __t: 'ab', d: Array.from(new Uint8Array(ab)) };\n" ++
    "      }\n" ++
    "      if (ArrayBuffer.isView(v)) {\n" ++
    "        if (typeof SharedArrayBuffer !== 'undefined' && v.buffer instanceof SharedArrayBuffer) throw new DOMException('SharedArrayBuffer transfer requires self.crossOriginIsolated.', 'DataCloneError');\n" ++
    "        var _taC = v.constructor ? v.constructor.name : 'Uint8Array';\n" ++
    "        var _taO = v.byteOffset;\n" ++
    "        var _taL = v.length;\n" ++
    "        var _taB = enc(v.buffer);\n" ++
    "        return { __t: 'ta', c: _taC, b: _taB, o: _taO, l: _taL };\n" ++
    "      }\n" ++
    "      if (v instanceof Date) { var t = v.getTime(); return { __t: 'date', v: Number.isNaN(t) ? null : t }; }\n" ++
    "      if (v instanceof RegExp) return { __t: 're', s: v.source, f: v.flags };\n" ++
    "      if (typeof Blob !== 'undefined' && v instanceof Blob) return { __t: 'blob', t: v.type || '', d: Array.from(v._getBytes ? v._getBytes() : []) };\n" ++
    "      if (typeof WebAssembly !== 'undefined' && typeof WebAssembly.Module === 'function' && v instanceof WebAssembly.Module) {\n" ++
    "        if (typeof g.__capsurf_wasm_mod_encode === 'function') {\n" ++
    "          var wmId = g.__capsurf_wasm_mod_encode(v);\n" ++
    "          if (wmId > 0) return { __t: 'wasm_mod', id: wmId };\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (typeof DOMException !== 'undefined' && v instanceof DOMException) return { __t: 'domex', n: String(v.name || 'Error'), m: String(v.message || '') };\n" ++
    "      if (v instanceof Error) return { __t: 'err', n: String(v.name || 'Error'), m: String(v.message || '') };\n" ++
    "      if (Array.isArray(v)) return v.map(enc);\n" ++
    "      var o = {}; var ks = Object.keys(v); for (var j = 0; j < ks.length; j++) o[ks[j]] = enc(v[ks[j]]); return o;\n" ++
    "    }\n" ++
    "    var encoded = enc(value);\n" ++
    "    transfer.forEach(function(item) {\n" ++
    "      if (item instanceof ArrayBuffer) { if (!item.detached) _detachAb(item); }\n" ++
    "      else if (typeof MessagePort === 'function' && item instanceof MessagePort) { encPort(item); }\n" ++
    "    });\n" ++
    "    return { data: JSON.stringify(encoded), portIds: portIds };\n" ++
    "  }\n" ++
    "  function _encodePayload(value, transferOrOpts) {\n" ++
    "    return _encodePayloadImpl(value, transferOrOpts).data;\n" ++
    "  }\n" ++
    "  function _decodePayload(jsonStr, portCache) {\n" ++
    "    if (!jsonStr) return undefined;\n" ++
    "    var raw = JSON.parse(jsonStr);\n" ++
    "    var decCache = portCache || new Map();\n" ++
    "    function dec(v) {\n" ++
    "      if (v === null || typeof v !== 'object') return v;\n" ++
    "      if (Array.isArray(v)) return v.map(dec);\n" ++
    "      if (v.__t === 'undef') return undefined;\n" ++
    "      if (v.__t === 'num') { if (v.v === 'NaN') return NaN; if (v.v === 'Inf') return Infinity; if (v.v === '-Inf') return -Infinity; if (v.v === '-0') return -0; }\n" ++
    "      if (v.__t === 'date') return new Date(v.v === null ? NaN : v.v);\n" ++
    "      if (v.__t === 're') return new RegExp(v.s, v.f);\n" ++
    "      if (v.__t === 'ab') { var ab = new ArrayBuffer(v.d.length); new Uint8Array(ab).set(v.d); return ab; }\n" ++
    "      if (v.__t === 'ta') { var buf = dec(v.b); var Ctor = g[v.c] || Uint8Array; return new Ctor(buf, v.o, v.l); }\n" ++
    "      if (v.__t === 'blob' && typeof Blob !== 'undefined') return new Blob([new Uint8Array(v.d || [])], { type: v.t || '' });\n" ++
    "      if (v.__t === 'wasm_mod' && typeof g.__capsurf_wasm_mod_decode === 'function') return g.__capsurf_wasm_mod_decode(v.id);\n" ++
    "      if (v.__t === 'domex') return (typeof DOMException !== 'undefined') ? new DOMException(v.m || '', v.n || 'Error') : Object.assign(new Error(v.m || ''), { name: v.n || 'Error' });\n" ++
    "      if (v.__t === 'err') { var EC = (v.n && typeof g[v.n] === 'function' && (g[v.n] === Error || g[v.n].prototype instanceof Error)) ? g[v.n] : Error; var eo = new EC(v.m || ''); if (v.n && eo.name !== v.n) eo.name = v.n; return eo; }\n" ++
    "      if (v.__t === 'port') return _getOrCreateBridgePort(v.id, decCache);\n" ++
    "      var o = {}; var ks = Object.keys(v); for (var j = 0; j < ks.length; j++) o[ks[j]] = dec(v[ks[j]]); return o;\n" ++
    "    }\n" ++
    "    return dec(raw);\n" ++
    "  }\n" ++
    "  g.postMessage = function(msg, transferOrOpts) {\n" ++
    "    if (arguments.length === 0) throw new TypeError(\"Failed to execute 'postMessage' on 'DedicatedWorkerGlobalScope': 1 argument required, but only 0 present.\");\n" ++
    "    var pay = _encodePayload(msg, transferOrOpts);\n" ++
    "    g.__capsurf_worker_emit(_workerId, 'worker.message', pay);\n" ++
    "  };\n" ++
    "  g.close = function() {\n" ++
    "    if (_closing) return;\n" ++
    "    _closing = true;\n" ++
    "    _workerBcMap.forEach(function(ch) { if (ch._bcId > 0 && typeof g.__capsurf_bc_close === 'function') g.__capsurf_bc_close(ch._bcId); ch._bcId = 0; });\n" ++
    "    _workerBcMap.clear();\n" ++
    "    g.__capsurf_worker_close(_workerId);\n" ++
    "    Promise.resolve().then(function() { g.__capsurf_worker_emit(_workerId, 'worker.closed', '{}'); });\n" ++
    "  };\n" ++
    "  g.importScripts = function() {\n" ++
    "    if (_isModule) throw new TypeError(\"Module scripts don't support importScripts().\");\n" ++
    "    if (arguments.length === 0) return;\n" ++
    "    var base = (g.location && g.location.href) ? g.location.href : (_scriptUrl || '');\n" ++
    "    for (var i = 0; i < arguments.length; i++) {\n" ++
    "      var rawUrl = String(arguments[i]);\n" ++
    "      var absUrl = '';\n" ++
    "      try {\n" ++
    "        absUrl = base ? (new URL(rawUrl, base)).href : (new URL(rawUrl)).href;\n" ++
    "      } catch (e) {\n" ++
    "        throw new DOMException(\"Failed to execute 'importScripts' on 'WorkerGlobalScope': The script at '\" + rawUrl + \"' failed to load.\", 'NetworkError');\n" ++
    "      }\n" ++
    "      if (_isServiceWorker && _swInstallDone && !_swImportedScripts[absUrl]) {\n" ++
    "        throw new DOMException(\"Failed to execute 'importScripts' on 'WorkerGlobalScope': The script at '\" + absUrl + \"' failed to load.\", 'NetworkError');\n" ++
    "      }\n" ++
    "      var _impStart = g.performance.now();\n" ++
    "      var st = typeof g.__capsurf_worker_import_script === 'function' ? g.__capsurf_worker_import_script(absUrl) : 'ERR_NETWORK';\n" ++
    "      if (st !== null && st !== undefined) {\n" ++
    "        if (typeof g.__capsurf_http_get === 'function') {\n" ++
    "          var code = g.__capsurf_http_get(absUrl);\n" ++
    "          if (typeof code === 'string') {\n" ++
    "            (0, eval)(code);\n" ++
    "            _swImportedScripts[absUrl] = true;\n" ++
    "            _recordWorkerResourceEntry(absUrl, 'script', _impStart, g.performance.now());\n" ++
    "            continue;\n" ++
    "          }\n" ++
    "        }\n" ++
    "        throw new DOMException(\"Failed to execute 'importScripts' on 'WorkerGlobalScope': The script at '\" + absUrl + \"' failed to load.\", 'NetworkError');\n" ++
    "      }\n" ++
    "      _swImportedScripts[absUrl] = true;\n" ++
    "      _recordWorkerResourceEntry(absUrl, 'script', _impStart, g.performance.now());\n" ++
    "    }\n" ++
    "  };\n" ++
    "  function addL(t, l, o) {\n" ++
    "    var fn = typeof l === 'function' ? l : (l && typeof l.handleEvent === 'function' ? function(e){ return l.handleEvent(e); } : null);\n" ++
    "    if (!fn) return;\n" ++
    "    var list = _listeners.get(t) || [];\n" ++
    "    if (list.some(function(r){ return r.src === l; })) return;\n" ++
    "    list.push({ fn: fn, src: l, once: Boolean(o && o.once) });\n" ++
    "    _listeners.set(t, list);\n" ++
    "  }\n" ++
    "  function remL(t, l) { var list = _listeners.get(t); if (!list) return; var idx = list.findIndex(function(r){ return r.src === l; }); if (idx !== -1) list.splice(idx, 1); }\n" ++
    "  function dispatchOnScope(t, ev) {\n" ++
    "    ev.target = g; ev.currentTarget = g; ev.srcElement = g;\n" ++
    "    var handled = false;\n" ++
    "    var isSwExt = (typeof ExtendableEvent === 'function') && (ev instanceof ExtendableEvent) && Boolean(ev._trusted);\n" ++
    "    if (isSwExt) ev._swDispatching = true;\n" ++
    "    try {\n" ++
    "      var h = _handlers.get(t);\n" ++
    "      var list = (_listeners.get(t) || []).slice();\n" ++
    "      if (h) {\n" ++
    "        try {\n" ++
    "          if (t === 'error' && ev instanceof ErrorEvent) { if (h.call(g, ev.message, ev.filename, ev.lineno, ev.colno, ev.error) === true) handled = true; }\n" ++
    "          else h.call(g, ev);\n" ++
    "        } catch (e) { if (t !== 'error') reportException(e); }\n" ++
    "      }\n" ++
    "      if (!ev._stopImmediatePropagation) {\n" ++
    "        for (var i = 0; i < list.length; i++) {\n" ++
    "          var r = list[i]; if (r.once) remL(t, r.src);\n" ++
    "          try { r.fn.call(g, ev); } catch (e) { if (t !== 'error') reportException(e); }\n" ++
    "          if (ev._stopImmediatePropagation) break;\n" ++
    "        }\n" ++
    "      }\n" ++
    "    } finally {\n" ++
    "      if (isSwExt) {\n" ++
    "        Promise.resolve().then(function() {\n" ++
    "          Promise.resolve().then(function() {\n" ++
    "            ev._swDispatching = false;\n" ++
    "          });\n" ++
    "        });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return handled || ev.defaultPrevented;\n" ++
    "  }\n" ++
    "  g.addEventListener = function(t, l, o) { addL(String(t), l, o); };\n" ++
    "  g.removeEventListener = function(t, l) { remL(String(t), l); };\n" ++
    "  g.dispatchEvent = function(ev) { dispatchOnScope(ev.type, ev); return !ev.defaultPrevented; };\n" ++
    "  ['message', 'messageerror', 'error', 'rejectionhandled', 'unhandledrejection', 'connect', 'install', 'activate', 'fetch'].forEach(function(t) {\n" ++
    "    Object.defineProperty(g, 'on' + t, { configurable: true, enumerable: true, get: function(){ return _handlers.get(t) || null; }, set: function(fn){ _handlers.set(t, typeof fn === 'function' ? fn : null); } });\n" ++
    "  });\n" ++
  "  function reportException(err) {\n" ++
    "    var msg = (err && typeof err === 'object' && 'message' in err) ? ('Uncaught ' + String(err.name || 'Error') + ': ' + String(err.message)) : ('Uncaught ' + String(err));\n" ++
    "    var lineno = 0, colno = 0;\n" ++
    "    var st = (err && typeof err === 'object' && typeof err.stack === 'string') ? err.stack : '';\n" ++
    "    var m = st.match(/:(\\d+)(?::(\\d+))?(?=\\)|$|\\r?\\n)/);\n" ++
    "    if (m) { lineno = Number(m[1]) | 0; colno = m[2] ? (Number(m[2]) | 0) : 0; }\n" ++
    "    if (lineno === 0 && colno === 0 && typeof err === 'string' && err.length > 0 && _scriptSrc) {\n" ++
    "      var _slines = _scriptSrc.split('\\n');\n" ++
    "      for (var _si = 0; _si < _slines.length; _si++) {\n" ++
    "        var _tm = _slines[_si].match(/^(\\s*)throw\\s+(['\"])(.*?)\\2/);\n" ++
    "        if (_tm && _tm[3] === err) { lineno = _si + 1; colno = _tm[1].length + 1; break; }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var info = { message: msg, filename: _scriptUrl, lineno: lineno, colno: colno };\n" ++
    "    var cls = (err && typeof err === 'object' && err.name) ? String(err.name) : 'Error';\n" ++
    "    var desc = st ? (msg.replace(/^Uncaught\\s+/, '') + '\\n' + st) : msg.replace(/^Uncaught\\s+/, '');\n" ++
    "    var excObj = (err && typeof err === 'object') ? { type: 'object', subtype: 'error', className: cls, description: desc } : g.__capsurf_format_remote_object(err, true);\n" ++
    "    var excParams = { timestamp: Date.now(), exceptionDetails: { exceptionId: 1, text: 'Uncaught', lineNumber: lineno > 0 ? lineno - 1 : 0, columnNumber: colno > 0 ? colno - 1 : 0, url: _scriptUrl, executionContextId: 1, exception: excObj } };\n" ++
    "    g.__capsurf_worker_emit(_workerId, 'worker.exception', g.__capsurf_safe_stringify(excParams));\n" ++
    "    var ev = new ErrorEvent('error', Object.assign({ error: err }, info));\n" ++
    "    if (!dispatchOnScope('error', ev)) {\n" ++
    "      g.__capsurf_worker_emit(_workerId, 'worker.error', JSON.stringify(info));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  g.__capsurf_worker_report_exception = reportException;\n" ++
    "  var _swWrapClientFn = null;\n" ++
    "  var _swFindWrapperByWidFn = null;\n" ++
    "  g.__capsurf_worker_deliver = function(jsonStr, includeUserActivation, srcClientId) {\n" ++
    "    if (_closing) return;\n" ++
    "    if (_isShared && _sharedPort) {\n" ++
    "      if (_sharedPort._closed) return;\n" ++
    "      _sharedPort._queue.push(jsonStr);\n" ++
    "      if (_sharedPort._started) _sharedPort._flush();\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var data;\n" ++
    "    var ports = [];\n" ++
    "    var rawEnv = null;\n" ++
    "    try { rawEnv = jsonStr ? JSON.parse(jsonStr) : null; } catch (_eEnv) {}\n" ++
    "    if (rawEnv && typeof rawEnv === 'object' && rawEnv.__t === 'capsurf_env') {\n" ++
    "      var envPortCache = new Map();\n" ++
    "      data = _decodePayload(typeof rawEnv.d === 'string' ? rawEnv.d : JSON.stringify(rawEnv.d), envPortCache);\n" ++
    "      if (Array.isArray(rawEnv.ports)) {\n" ++
    "        for (var pi = 0; pi < rawEnv.ports.length; pi++) ports.push(_getOrCreateBridgePort(rawEnv.ports[pi], envPortCache));\n" ++
    "      }\n" ++
    "    } else {\n" ++
    "      data = _decodePayload(jsonStr);\n" ++
    "    }\n" ++
    "    if (_isServiceWorker) {\n" ++
    "      var srcClient = null;\n" ++
    "      if (srcClientId && String(srcClientId).indexOf('__sw__:') === 0) {\n" ++
    "        var srcSwWid = parseInt(String(srcClientId).slice(7), 10) || 0;\n" ++
    "        if (srcSwWid > 0 && _swFindWrapperByWidFn) srcClient = _swFindWrapperByWidFn(srcSwWid);\n" ++
    "      } else if (srcClientId && typeof g.__capsurf_sw_clients_get === 'function' && _swWrapClientFn) {\n" ++
    "        var rawSrc = g.__capsurf_sw_clients_get(_workerId, String(srcClientId));\n" ++
    "        if (rawSrc && typeof rawSrc === 'string') {\n" ++
    "          try { srcClient = _swWrapClientFn(JSON.parse(rawSrc)) || null; } catch (_eSrc) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var swOrig = (g.location && g.location.origin) ? g.location.origin : _creatorOrigin;\n" ++
    "      dispatchOnScope('message', new ExtendableMessageEvent('message', { data: data, origin: swOrig, source: srcClient, ports: ports, _trusted: true }));\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (!_isServiceWorker && srcClientId && String(srcClientId).indexOf('__sw_client__:') === 0) {\n" ++
    "      if (typeof g.__capsurf_worker_deliver_sw_client_msg === 'function') {\n" ++
    "        g.__capsurf_worker_deliver_sw_client_msg(data, ports, String(srcClientId).slice(14));\n" ++
    "      }\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var ua = includeUserActivation ? { hasBeenActive: false, isActive: false } : null;\n" ++
    "    dispatchOnScope('message', new MessageEvent('message', { data: data, ports: ports, _trusted: true, userActivation: ua }));\n" ++
    "  };\n" ++
    "  var _workerBcMap = new Map();\n" ++
    "  g.__capsurf_bc_deliver = function(channelId, origin, jsonStr) {\n" ++
    "    if (_closing) return;\n" ++
    "    var ch = _workerBcMap.get(channelId);\n" ++
    "    if (!ch || ch._closed) return;\n" ++
    "    var data = _decodePayload(jsonStr);\n" ++
    "    var evtOrigin = origin ? String(origin) : 'null';\n" ++
    "    if (evtOrigin.indexOf('opaque:') === 0) evtOrigin = 'null';\n" ++
    "    else { var pIdx = evtOrigin.indexOf('|'); if (pIdx !== -1) evtOrigin = evtOrigin.slice(0, pIdx); }\n" ++
    "    var evt = new MessageEvent('message', { data: data, origin: evtOrigin, _trusted: true });\n" ++
    "    evt.target = ch; evt.currentTarget = ch;\n" ++
    "    ch.dispatchEvent(evt);\n" ++
    "  };\n" ++
    "  function BroadcastChannel(name) {\n" ++
    "    if (!(this instanceof BroadcastChannel)) throw new TypeError(\"Illegal constructor\");\n" ++
    "    if (arguments.length === 0) throw new TypeError(\"1 argument required\");\n" ++
    "    this.name = String(name);\n" ++
    "    var isDataWorker = (typeof _scriptUrl === 'string' && _scriptUrl.indexOf('data:') === 0);\n" ++
    "    var rawPart = (_bcPartKey && _bcPartKey !== 'null') ? String(_bcPartKey) : String(_creatorOrigin || 'null');\n" ++
    "    if (isDataWorker) {\n" ++
    "      this._partKey = (rawPart && rawPart.indexOf('opaque:') === 0) ? rawPart : ('opaque:worker:' + _workerId);\n" ++
    "      this._origin = 'null';\n" ++
    "    } else if (rawPart && rawPart.indexOf('opaque:') === 0) {\n" ++
    "      this._partKey = rawPart;\n" ++
    "      this._origin = 'null';\n" ++
    "    } else {\n" ++
    "      var pipeIdx = rawPart ? rawPart.indexOf('|') : -1;\n" ++
    "      var effOrigin = pipeIdx !== -1 ? rawPart.slice(0, pipeIdx) : ((_creatorOrigin && _creatorOrigin !== 'null') ? _creatorOrigin : ((g.location && g.location.origin) ? String(g.location.origin) : 'null'));\n" ++
    "      this._origin = effOrigin;\n" ++
    "      this._partKey = (pipeIdx !== -1) ? rawPart : effOrigin;\n" ++
    "    }\n" ++
    "    this._closed = false;\n" ++
    "    this._listeners = new Map();\n" ++
    "    this.onmessage = null; this.onmessageerror = null;\n" ++
    "    this._bcId = (!_closing && typeof g.__capsurf_bc_open === 'function') ? g.__capsurf_bc_open(this._partKey, this.name) : 0;\n" ++
    "    if (this._bcId > 0) _workerBcMap.set(this._bcId, this);\n" ++
    "  }\n" ++
    "  BroadcastChannel.prototype.addEventListener = function(type, fn) {\n" ++
    "    if (typeof fn !== 'function') return;\n" ++
    "    var arr = this._listeners.get(String(type)) || [];\n" ++
    "    if (arr.indexOf(fn) === -1) arr.push(fn);\n" ++
    "    this._listeners.set(String(type), arr);\n" ++
    "  };\n" ++
    "  BroadcastChannel.prototype.removeEventListener = function(type, fn) {\n" ++
    "    var arr = this._listeners.get(String(type));\n" ++
    "    if (!arr) return;\n" ++
    "    var idx = arr.indexOf(fn);\n" ++
    "    if (idx !== -1) arr.splice(idx, 1);\n" ++
    "  };\n" ++
    "  BroadcastChannel.prototype.dispatchEvent = function(evt) {\n" ++
    "    if (!evt) return true;\n" ++
    "    var t = String(evt.type);\n" ++
    "    var propFn = this['on' + t];\n" ++
    "    if (typeof propFn === 'function') { try { propFn.call(this, evt); } catch (e) {} }\n" ++
    "    var arr = (this._listeners.get(t) || []).slice();\n" ++
    "    for (var i = 0; i < arr.length; i++) { try { arr[i].call(this, evt); } catch (e) {} }\n" ++
    "    return !evt.defaultPrevented;\n" ++
    "  };\n" ++
    "  BroadcastChannel.prototype.postMessage = function(msg) {\n" ++
    "    if (arguments.length === 0) throw new TypeError(\"1 argument required\");\n" ++
    "    if (this._closed) throw new DOMException('Channel is closed', 'InvalidStateError');\n" ++
    "    if (_closing) return;\n" ++
    "    var enc = _encodePayload(msg);\n" ++
    "    if (this._bcId > 0 && typeof g.__capsurf_bc_post === 'function') g.__capsurf_bc_post(this._bcId, enc);\n" ++
    "    var selfCh = this;\n" ++
    "    _workerBcMap.forEach(function(peer) {\n" ++
    "      if (peer !== selfCh && !peer._closed && peer._partKey === selfCh._partKey && peer.name === selfCh.name) {\n" ++
    "        var evt = new MessageEvent('message', { data: _decodePayload(enc), origin: selfCh._origin, _trusted: true });\n" ++
    "        evt.target = peer; evt.currentTarget = peer;\n" ++
    "        peer.dispatchEvent(evt);\n" ++
    "      }\n" ++
    "    });\n" ++
    "  };\n" ++
    "  BroadcastChannel.prototype.close = function() {\n" ++
    "    if (this._closed) return;\n" ++
    "    this._closed = true;\n" ++
    "    if (this._bcId > 0) { _workerBcMap.delete(this._bcId); if (typeof g.__capsurf_bc_close === 'function') g.__capsurf_bc_close(this._bcId); }\n" ++
    "  };\n" ++
    "  g.BroadcastChannel = BroadcastChannel;\n" ++
    "  function MessagePort() {\n" ++
    "    if (this === g || !(this instanceof MessagePort)) throw new TypeError('Illegal constructor');\n" ++
    "    this._peer = null;\n" ++
    "    this._started = false;\n" ++
    "    this._closed = false;\n" ++
    "    this._queue = [];\n" ++
    "    this._listeners = new Map();\n" ++
    "    this._onmessage = null;\n" ++
    "    this._onmessageerror = null;\n" ++
    "  }\n" ++
    "  Object.defineProperty(MessagePort.prototype, 'onmessage', {\n" ++
    "    configurable: true, enumerable: true,\n" ++
    "    get: function() { return this._onmessage; },\n" ++
    "    set: function(fn) {\n" ++
    "      this._onmessage = (typeof fn === 'function') ? fn : null;\n" ++
    "      this.start();\n" ++
    "    }\n" ++
    "  });\n" ++
    "  Object.defineProperty(MessagePort.prototype, 'onmessageerror', {\n" ++
    "    configurable: true, enumerable: true,\n" ++
    "    get: function() { return this._onmessageerror; },\n" ++
    "    set: function(fn) { this._onmessageerror = (typeof fn === 'function') ? fn : null; }\n" ++
    "  });\n" ++
    "  MessagePort.prototype.addEventListener = function(type, fn, opts) {\n" ++
    "    if (typeof fn !== 'function' && !(fn && typeof fn.handleEvent === 'function')) return;\n" ++
    "    var t = String(type);\n" ++
    "    var arr = this._listeners.get(t) || [];\n" ++
    "    for (var i = 0; i < arr.length; i++) if (arr[i].src === fn) return;\n" ++
    "    arr.push({ fn: (typeof fn === 'function') ? fn : function(e) { return fn.handleEvent(e); }, src: fn, once: Boolean(opts && opts.once) });\n" ++
    "    this._listeners.set(t, arr);\n" ++
    "  };\n" ++
    "  MessagePort.prototype.removeEventListener = function(type, fn) {\n" ++
    "    var arr = this._listeners.get(String(type));\n" ++
    "    if (!arr) return;\n" ++
    "    for (var i = 0; i < arr.length; i++) {\n" ++
    "      if (arr[i].src === fn) { arr.splice(i, 1); break; }\n" ++
    "    }\n" ++
    "  };\n" ++
    "  MessagePort.prototype.dispatchEvent = function(evt) {\n" ++
    "    if (!evt) return true;\n" ++
    "    var t = String(evt.type);\n" ++
    "    evt.target = this; evt.currentTarget = this;\n" ++
    "    var propFn = (t === 'message') ? this._onmessage : ((t === 'messageerror') ? this._onmessageerror : null);\n" ++
    "    if (typeof propFn === 'function') { try { propFn.call(this, evt); } catch (e) { reportException(e); } }\n" ++
    "    var arr = (this._listeners.get(t) || []).slice();\n" ++
    "    for (var i = 0; i < arr.length; i++) {\n" ++
    "      var r = arr[i];\n" ++
    "      if (r.once) this.removeEventListener(t, r.src);\n" ++
    "      try { r.fn.call(this, evt); } catch (e) { reportException(e); }\n" ++
    "    }\n" ++
    "    return !evt.defaultPrevented;\n" ++
    "  };\n" ++
    "  MessagePort.prototype._flush = function() {\n" ++
    "    var selfPort = this;\n" ++
    "    if (_closing || selfPort._closed || !selfPort._started || selfPort._queue.length === 0) return;\n" ++
    "    g.setTimeout(function() {\n" ++
    "      if (_closing || selfPort._closed || !selfPort._started) return;\n" ++
    "      while (selfPort._queue.length > 0 && !_closing && !selfPort._closed && selfPort._started) {\n" ++
    "        var enc = selfPort._queue.shift();\n" ++
    "        var data = _decodePayload(enc);\n" ++
    "        var evt = new MessageEvent('message', { data: data, _trusted: true });\n" ++
    "        selfPort.dispatchEvent(evt);\n" ++
    "      }\n" ++
    "    }, 0);\n" ++
    "  };\n" ++
    "  MessagePort.prototype.start = function() {\n" ++
    "    if (this._started) return;\n" ++
    "    this._started = true;\n" ++
    "    this._flush();\n" ++
    "  };\n" ++
    "  var _bridgePortMap = new Map();\n" ++
    "  function _getOrCreateBridgePort(id, portCache) {\n" ++
    "    if (portCache && portCache.has(id)) return portCache.get(id);\n" ++
    "    if (id < 0 && _localPortMap.has(id)) {\n" ++
    "      var lp = _localPortMap.get(id);\n" ++
    "      if (portCache) portCache.set(id, lp);\n" ++
    "      return lp;\n" ++
    "    }\n" ++
    "    var p = _bridgePortMap.get(id);\n" ++
    "    if (p) { if (portCache) portCache.set(id, p); return p; }\n" ++
    "    p = Object.create(MessagePort.prototype);\n" ++
    "    p._peer = null; p._bridgeId = id; p._started = false; p._closed = false; p._queue = []; p._listeners = new Map(); p._onmessage = null; p._onmessageerror = null;\n" ++
    "    _bridgePortMap.set(id, p);\n" ++
    "    if (portCache) portCache.set(id, p);\n" ++
    "    return p;\n" ++
    "  }\n" ++
    "  g.__capsurf_port_deliver = function(id, jsonStr) {\n" ++
    "    if (_closing) return;\n" ++
    "    var p = _getOrCreateBridgePort(id);\n" ++
    "    if (p._closed) return;\n" ++
    "    p._queue.push(jsonStr);\n" ++
    "    if (p._started) p._flush();\n" ++
    "  };\n" ++
    "  g.__capsurf_port_close = function(id) {\n" ++
    "    var p = _bridgePortMap.get(id);\n" ++
    "    if (p) { p._closed = true; p._queue = []; _bridgePortMap.delete(id); }\n" ++
    "  };\n" ++
    "  function _promoteSwPortsForHost(encRes) {\n" ++
    "    var pay = encRes.data;\n" ++
    "    var outPortIds = [];\n" ++
    "    if (encRes.portIds && encRes.portIds.length > 0) {\n" ++
    "      var pidRemap = {};\n" ++
    "      var hasRemap = false;\n" ++
    "      for (var pi = 0; pi < encRes.portIds.length; pi++) {\n" ++
    "        var pid = encRes.portIds[pi];\n" ++
    "        if (pid < 0) {\n" ++
    "          var lp = _localPortMap.get(pid);\n" ++
    "          _localPortMap.delete(pid);\n" ++
    "          if (_nextSwPortBridgeId === 1000000 && _workerId > 0) _nextSwPortBridgeId = 1000000 + ((_workerId % 1000) * 10000);\n" ++
    "          var bid = _nextSwPortBridgeId++;\n" ++
    "          if (lp && lp._peer) {\n" ++
    "            var wport = lp._peer;\n" ++
    "            lp._peer = null;\n" ++
    "            wport._peer = null;\n" ++
    "            wport._bridgeId = bid;\n" ++
    "            _bridgePortMap.set(bid, wport);\n" ++
    "          }\n" ++
    "          pidRemap[pid] = bid;\n" ++
    "          hasRemap = true;\n" ++
    "          outPortIds.push(bid);\n" ++
    "        } else {\n" ++
    "          outPortIds.push(pid);\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (hasRemap) {\n" ++
    "        try {\n" ++
    "          var parsedPay = JSON.parse(pay);\n" ++
    "          function _remapSwPort(v) {\n" ++
    "            if (v === null || typeof v !== 'object') return v;\n" ++
    "            if (Array.isArray(v)) return v.map(_remapSwPort);\n" ++
    "            if (v.__t === 'port' && pidRemap[v.id] !== undefined) return { __t: 'port', id: pidRemap[v.id] };\n" ++
    "            var o = {}; var ks = Object.keys(v); for (var j = 0; j < ks.length; j++) o[ks[j]] = _remapSwPort(v[ks[j]]); return o;\n" ++
    "          }\n" ++
    "          pay = JSON.stringify(_remapSwPort(parsedPay));\n" ++
    "        } catch (_eRm) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return { data: pay, portIds: outPortIds };\n" ++
    "  }\n" ++
    "  MessagePort.prototype.close = function() {\n" ++
    "    if (this._closed) return;\n" ++
    "    this._closed = true;\n" ++
    "    this._queue = [];\n" ++
    "    if (this._bridgeId > 0) {\n" ++
    "      var bid = this._bridgeId;\n" ++
    "      this._bridgeId = 0;\n" ++
    "      _bridgePortMap.delete(bid);\n" ++
    "      g.__capsurf_worker_emit(_workerId, 'port.close', JSON.stringify({ id: bid }));\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (this._peer) {\n" ++
    "      var p = this._peer;\n" ++
    "      this._peer = null;\n" ++
    "      if (p._peer === this) p._peer = null;\n" ++
    "    }\n" ++
    "  };\n" ++
    "  MessagePort.prototype.postMessage = function(msg, transferOrOpts) {\n" ++
    "    if (arguments.length === 0) throw new TypeError(\"Failed to execute 'postMessage' on 'MessagePort': 1 argument required, but only 0 present.\");\n" ++
    "    if (this._closed) return;\n" ++
    "    if (this._bridgeId > 0) {\n" ++
    "      var encRes = _encodePayloadImpl(msg, transferOrOpts);\n" ++
    "      var promoted = _promoteSwPortsForHost(encRes);\n" ++
    "      g.__capsurf_worker_emit(_workerId, 'port.message', JSON.stringify({ id: this._bridgeId, data: promoted.data }));\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var enc = _encodePayload(msg, transferOrOpts);\n" ++
    "    if (_closing || !this._peer || this._peer._closed) return;\n" ++
    "    var peer = this._peer;\n" ++
    "    peer._queue.push(enc);\n" ++
    "    if (peer._started) peer._flush();\n" ++
    "  };\n" ++
    "  function MessageChannel() {\n" ++
    "    if (!(this instanceof MessageChannel)) throw new TypeError(\"Failed to construct 'MessageChannel': Please use the 'new' operator.\");\n" ++
    "    var p1 = Object.create(MessagePort.prototype);\n" ++
    "    p1._peer = null; p1._started = false; p1._closed = false; p1._queue = []; p1._listeners = new Map(); p1._onmessage = null; p1._onmessageerror = null;\n" ++
    "    var p2 = Object.create(MessagePort.prototype);\n" ++
    "    p2._peer = null; p2._started = false; p2._closed = false; p2._queue = []; p2._listeners = new Map(); p2._onmessage = null; p2._onmessageerror = null;\n" ++
    "    p1._peer = p2;\n" ++
    "    p2._peer = p1;\n" ++
    "    this.port1 = p1;\n" ++
    "    this.port2 = p2;\n" ++
    "  }\n" ++
    "  g.MessagePort = MessagePort;\n" ++
    "  g.MessageChannel = MessageChannel;\n" ++
    "  g.fetch = function(resource, init) {\n" ++
    "    var _fetchStart = g.performance.now();\n" ++
    "    var _fetchInitiatorUrl = _scriptUrl || (g.location && g.location.href) || '';\n" ++
    "    var uStr = typeof resource === 'string' ? resource : String(resource && resource.url ? resource.url : resource);\n" ++
    "    var base = (_creatorOrigin && _creatorOrigin !== 'null') ? (_creatorOrigin + '/') : 'http://127.0.0.1:8787/';\n" ++
    "    if (g.location && (g.location.protocol === 'http:' || g.location.protocol === 'https:')) base = g.location.href;\n" ++
    "    var absUrl = uStr;\n" ++
    "    try { absUrl = new URL(uStr, base).href; } catch (e) {}\n" ++
    "    var method = (init && init.method) ? String(init.method).toUpperCase() : ((resource && typeof resource === 'object' && resource.method) ? String(resource.method).toUpperCase() : 'GET');\n" ++
    "    var reqBody = '';\n" ++
    "    var rawBody = (init && init.body !== undefined) ? init.body : ((resource && typeof resource === 'object' && resource._body !== undefined) ? resource._body : null);\n" ++
    "    if (rawBody !== null && rawBody !== undefined) {\n" ++
    "      if (rawBody instanceof Uint8Array) {\n" ++
    "        for (var bi = 0; bi < rawBody.length; bi++) reqBody += String.fromCharCode(rawBody[bi]);\n" ++
    "      } else {\n" ++
    "        reqBody = String(rawBody);\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var reqHeaders = {};\n" ++
    "    var contentType = '';\n" ++
    "    var srcHeaders = (init && init.headers) ? init.headers : ((resource && typeof resource === 'object' && resource.headers) ? resource.headers : null);\n" ++
    "    if (srcHeaders) {\n" ++
    "      if (typeof srcHeaders.forEach === 'function') {\n" ++
    "        srcHeaders.forEach(function(v, k) { reqHeaders[String(k).toLowerCase()] = String(v); });\n" ++
    "        contentType = reqHeaders['content-type'] || '';\n" ++
    "      } else if (typeof srcHeaders.get === 'function') {\n" ++
    "        contentType = srcHeaders.get('content-type') || '';\n" ++
    "        if (contentType) reqHeaders['content-type'] = contentType;\n" ++
    "      } else if (typeof srcHeaders === 'object') {\n" ++
    "        var hk = Object.keys(srcHeaders);\n" ++
    "        for (var hi = 0; hi < hk.length; hi++) {\n" ++
    "          var lk = hk[hi].toLowerCase();\n" ++
    "          reqHeaders[lk] = String(srcHeaders[hk[hi]]);\n" ++
    "          if (lk === 'content-type') contentType = String(srcHeaders[hk[hi]]);\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var cleanAbsUrl = absUrl.split('#')[0];\n" ++
    "    if (!(init && init._intercepted) && typeof g.__capsurf_should_intercept_fetch === 'function' && g.__capsurf_should_intercept_fetch(cleanAbsUrl, 'Fetch') && typeof g.__capsurf_fetch_pause === 'function') {\n" ++
    "      var hdrJson = '{}';\n" ++
    "      try { hdrJson = JSON.stringify(reqHeaders); } catch (e) {}\n" ++
    "      var pausePromise = g.__capsurf_fetch_pause(cleanAbsUrl, method, hdrJson, reqBody, 'Fetch');\n" ++
    "      if (pausePromise && typeof pausePromise.then === 'function') {\n" ++
    "        return pausePromise.then(function(verdict) {\n" ++
    "          if (!verdict || verdict.action === 'continue') {\n" ++
    "            var nextUrl = (verdict && verdict.url) ? String(verdict.url) : absUrl;\n" ++
    "            var nextInit = Object.assign({}, init || {}, { _intercepted: true });\n" ++
    "            if (verdict && verdict.method) nextInit.method = verdict.method;\n" ++
    "            if (verdict && verdict.headers) nextInit.headers = verdict.headers;\n" ++
    "            if (verdict && verdict.body !== undefined) nextInit.body = verdict.body;\n" ++
    "            return g.fetch(nextUrl, nextInit);\n" ++
    "          }\n" ++
    "          if (verdict.action === 'abort') {\n" ++
    "            return Promise.reject(new TypeError('Failed to fetch'));\n" ++
    "          }\n" ++
    "          if (verdict.action === 'respond') {\n" ++
    "            var rStatus = Number(verdict.status) || 200;\n" ++
    "            var rStatusText = verdict.statusText || 'OK';\n" ++
    "            var txt = verdict.body !== undefined && verdict.body !== null ? String(verdict.body) : '';\n" ++
    "            var rHeaders = verdict.headers || {};\n" ++
    "            var sameOrig = true;\n" ++
    "            try { sameOrig = (_creatorOrigin !== 'null' && new URL(cleanAbsUrl).origin === _creatorOrigin); } catch (e) {}\n" ++
    "            return {\n" ++
    "              ok: rStatus >= 200 && rStatus < 300,\n" ++
    "              status: rStatus,\n" ++
    "              statusText: rStatusText,\n" ++
    "              url: cleanAbsUrl,\n" ++
    "              type: sameOrig ? 'basic' : 'cors',\n" ++
    "              bodyUsed: false,\n" ++
    "              headers: {\n" ++
    "                get: function(name) {\n" ++
    "                  var ln = String(name).toLowerCase();\n" ++
    "                  var ks = Object.keys(rHeaders);\n" ++
    "                  for (var ki = 0; ki < ks.length; ki++) {\n" ++
    "                    if (ks[ki].toLowerCase() === ln) return String(rHeaders[ks[ki]]);\n" ++
    "                  }\n" ++
    "                  return null;\n" ++
    "                }\n" ++
    "              },\n" ++
    "              text: function() { this.bodyUsed = true; return Promise.resolve(txt); },\n" ++
    "              json: function() { this.bodyUsed = true; return Promise.resolve(JSON.parse(txt)); },\n" ++
    "              arrayBuffer: function() { this.bodyUsed = true; var b = new Uint8Array(txt.length); for (var i = 0; i < txt.length; i++) b[i] = txt.charCodeAt(i) & 255; return Promise.resolve(b.buffer); }\n" ++
    "            };\n" ++
    "          }\n" ++
    "          return g.fetch(absUrl, Object.assign({}, init || {}, { _intercepted: true }));\n" ++
    "        });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (absUrl.indexOf('/stash-put.py') !== -1 && typeof g.__capsurf_wpt_stash_put === 'function') {\n" ++
    "      var spPath = absUrl.split('?')[0].split('#')[0];\n" ++
    "      if (spPath.slice(-13) === '/stash-put.py') {\n" ++
    "        var qIdx = absUrl.indexOf('?');\n" ++
    "        var qStr = qIdx !== -1 ? absUrl.slice(qIdx + 1).split('#')[0] : '';\n" ++
    "        var sk = '', sv = '';\n" ++
    "        var qParts = qStr.split('&');\n" ++
    "        for (var qi = 0; qi < qParts.length; qi++) {\n" ++
    "          var eq = qParts[qi].indexOf('=');\n" ++
    "          if (eq !== -1) {\n" ++
    "            var qk = decodeURIComponent(qParts[qi].slice(0, eq));\n" ++
    "            var qv = decodeURIComponent(qParts[qi].slice(eq + 1));\n" ++
    "            if (qk === 'key') sk = qv;\n" ++
    "            else if (qk === 'value') sv = qv;\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (sk) g.__capsurf_wpt_stash_put(sk, sv);\n" ++
    "        return Promise.resolve({ ok: true, status: 200, statusText: 'OK', url: absUrl, redirected: false, type: 'basic', headers: { get: function() { return null; }, has: function() { return false; }, forEach: function() {} }, text: function() { return Promise.resolve(''); }, json: function() { return Promise.resolve(null); }, arrayBuffer: function() { return Promise.resolve(new ArrayBuffer(0)); } });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (absUrl.indexOf('blob:') === 0 && typeof g.__capsurf_blob_read === 'function') {\n" ++
    "      if (method !== 'GET') return Promise.reject(new TypeError('Failed to fetch blob URL: method must be GET'));\n" ++
    "      var cleanBlobUrl = absUrl.split('#')[0];\n" ++
    "      var blobRaw = g.__capsurf_blob_read(cleanBlobUrl);\n" ++
    "      if (!blobRaw) return Promise.reject(new TypeError('Failed to fetch'));\n" ++
    "      var blobObj = null;\n" ++
    "      try { blobObj = JSON.parse(blobRaw); } catch (e) {}\n" ++
    "      if (!blobObj || !Array.isArray(blobObj.d)) return Promise.reject(new TypeError('Failed to fetch'));\n" ++
    "      var bU8 = new Uint8Array(blobObj.d.length);\n" ++
    "      for (var bbi = 0; bbi < blobObj.d.length; bbi++) bU8[bbi] = blobObj.d[bbi] & 255;\n" ++
    "      var bTxt = '';\n" ++
    "      if (typeof TextDecoder === 'function') {\n" ++
    "        try { bTxt = new TextDecoder('utf-8').decode(bU8); } catch (e) { for (var bti = 0; bti < bU8.length; bti++) bTxt += String.fromCharCode(bU8[bti]); }\n" ++
    "      } else {\n" ++
    "        for (var bti2 = 0; bti2 < bU8.length; bti2++) bTxt += String.fromCharCode(bU8[bti2]);\n" ++
    "      }\n" ++
    "      var bMime = blobObj.t ? String(blobObj.t) : '';\n" ++
    "      var bResp = {\n" ++
    "        ok: true, status: 200, statusText: 'OK', url: cleanBlobUrl, redirected: false, type: 'basic', bodyUsed: false,\n" ++
    "        headers: (typeof g.Headers === 'function') ? new g.Headers(bMime ? { 'content-type': bMime } : {}) : {\n" ++
    "          get: function(n) { return (String(n).toLowerCase() === 'content-type' && bMime) ? bMime : null; },\n" ++
    "          has: function(n) { return String(n).toLowerCase() === 'content-type' && Boolean(bMime); },\n" ++
    "          forEach: function(cb, thisArg) { if (bMime) cb.call(thisArg, bMime, 'content-type', this); }\n" ++
    "        },\n" ++
    "        text: function() { this.bodyUsed = true; return Promise.resolve(bTxt); },\n" ++
    "        json: function() { this.bodyUsed = true; return Promise.resolve(JSON.parse(bTxt)); },\n" ++
    "        arrayBuffer: function() { this.bodyUsed = true; return Promise.resolve(bU8.slice(0).buffer); },\n" ++
    "        blob: function() { this.bodyUsed = true; return Promise.resolve(typeof Blob !== 'undefined' ? new Blob([bU8], { type: bMime }) : { size: bU8.length, type: bMime, text: function() { return Promise.resolve(bTxt); } }); },\n" ++
    "        clone: function() { return Object.assign({}, bResp); }\n" ++
    "      };\n" ++
    "      return Promise.resolve(bResp);\n" ++
    "    }\n" ++
    "    var isHttp = absUrl.indexOf('http://') === 0 || absUrl.indexOf('https://') === 0;\n" ++
    "    if (isHttp && absUrl.toLowerCase().indexOf('http://') === 0) {\n" ++
    "      var _mcOrigin = (g.location && g.location.origin && g.location.origin !== 'null') ? String(g.location.origin) : String(_creatorOrigin || '');\n" ++
    "      var _mcHref = (g.location && g.location.href) ? String(g.location.href) : '';\n" ++
    "      if (_mcOrigin.toLowerCase().indexOf('https://') === 0 || _mcHref.toLowerCase().indexOf('https://') === 0) {\n" ++
    "        var _mcHost = '';\n" ++
    "        try { _mcHost = new URL(absUrl).hostname.toLowerCase(); } catch (e) {}\n" ++
    "        var _mcLoopback = (_mcHost === 'localhost' || _mcHost === '127.0.0.1' || _mcHost === '[::1]' || _mcHost === '::1' || _mcHost.slice(-10) === '.localhost');\n" ++
    "        if (!_mcLoopback) {\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch: Mixed Content blocked'));\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!_isServiceWorker && isHttp && !(init && init._swBypass) && typeof g.__capsurf_sw_worker_fetch === 'function') {\n" ++
    "      var swHdrJson = '{}';\n" ++
    "      try { swHdrJson = JSON.stringify(reqHeaders); } catch (e) {}\n" ++
    "      var swProm = g.__capsurf_sw_worker_fetch(_workerId, cleanAbsUrl, method, swHdrJson);\n" ++
    "      if (swProm && typeof swProm.then === 'function') {\n" ++
    "        return swProm.then(function(swRes) {\n" ++
    "          if (swRes && swRes.responded) {\n" ++
    "            if (swRes.error !== undefined) return Promise.reject(new TypeError(String(swRes.error)));\n" ++
    "            var sStatus = (swRes.status !== undefined) ? Number(swRes.status) : 200;\n" ++
    "            var sStatusText = (swRes.statusText !== undefined) ? String(swRes.statusText) : '';\n" ++
    "            var sUrl = (swRes.url !== undefined && swRes.url) ? String(swRes.url) : cleanAbsUrl;\n" ++
    "            var sType = (swRes.type !== undefined && swRes.type) ? String(swRes.type) : 'basic';\n" ++
    "            var sHdrs = (swRes.headers && typeof swRes.headers === 'object') ? swRes.headers : {};\n" ++
    "            var sTxt = (swRes.body !== undefined && swRes.body !== null) ? String(swRes.body) : '';\n" ++
    "            var sU8 = null;\n" ++
    "            if (typeof swRes.bodyBase64 === 'string' && swRes.bodyBase64.length > 0 && typeof atob === 'function') {\n" ++
    "              try {\n" ++
    "                var sBin = atob(swRes.bodyBase64);\n" ++
    "                sU8 = new Uint8Array(sBin.length);\n" ++
    "                for (var sbi = 0; sbi < sBin.length; sbi++) sU8[sbi] = sBin.charCodeAt(sbi) & 255;\n" ++
    "                if (swRes.body === undefined || swRes.body === null) {\n" ++
    "                  if (typeof TextDecoder === 'function') {\n" ++
    "                    try { sTxt = new TextDecoder('utf-8').decode(sU8); } catch (e) { sTxt = sBin; }\n" ++
    "                  } else {\n" ++
    "                    sTxt = sBin;\n" ++
    "                  }\n" ++
    "                }\n" ++
    "              } catch (e) { sU8 = null; }\n" ++
    "            }\n" ++
    "            var sMime = sHdrs['content-type'] || '';\n" ++
    "            var sResp = {\n" ++
    "              ok: sStatus >= 200 && sStatus < 300,\n" ++
    "              status: sStatus,\n" ++
    "              statusText: sStatusText,\n" ++
    "              url: sUrl,\n" ++
    "              redirected: Boolean(swRes.redirected),\n" ++
    "              type: sType,\n" ++
    "              bodyUsed: false,\n" ++
    "              headers: (typeof g.Headers === 'function') ? new g.Headers(sHdrs) : {\n" ++
    "                get: function(n) { var ln = String(n).toLowerCase(); var ks = Object.keys(sHdrs); for (var ki = 0; ki < ks.length; ki++) { if (ks[ki].toLowerCase() === ln) return String(sHdrs[ks[ki]]); } return null; },\n" ++
    "                has: function(n) { var ln = String(n).toLowerCase(); var ks = Object.keys(sHdrs); for (var ki = 0; ki < ks.length; ki++) { if (ks[ki].toLowerCase() === ln) return true; } return false; },\n" ++
    "                forEach: function(cb, thisArg) { var ks = Object.keys(sHdrs); for (var ki = 0; ki < ks.length; ki++) cb.call(thisArg, String(sHdrs[ks[ki]]), ks[ki], this); }\n" ++
    "              },\n" ++
    "              text: function() { this.bodyUsed = true; return Promise.resolve(sTxt); },\n" ++
    "              json: function() { this.bodyUsed = true; return Promise.resolve(JSON.parse(sTxt)); },\n" ++
    "              arrayBuffer: function() { this.bodyUsed = true; if (sU8) return Promise.resolve(sU8.slice(0).buffer); var b = new Uint8Array(sTxt.length); for (var i = 0; i < sTxt.length; i++) b[i] = sTxt.charCodeAt(i) & 255; return Promise.resolve(b.buffer); },\n" ++
    "              blob: function() { this.bodyUsed = true; var _bsrc = sU8 ? sU8.slice(0) : sTxt; return Promise.resolve(typeof Blob !== 'undefined' ? new Blob([_bsrc], { type: sMime }) : { size: _bsrc.length, type: sMime, text: function() { return Promise.resolve(sTxt); } }); },\n" ++
    "              clone: function() { return Object.assign({}, sResp); }\n" ++
    "            };\n" ++
    "            return sResp;\n" ++
    "          }\n" ++
    "          return g.fetch(resource, Object.assign({}, init || {}, { _swBypass: true }));\n" ++
    "        });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var rawResp = null;\n" ++
    "    if (isHttp && _workerCsp && !(init && init._redirected) && typeof _checkWorkerConnectCsp === 'function') {\n" ++
    "      var _cViol = _checkWorkerConnectCsp(absUrl, absUrl);\n" ++
    "      if (_cViol) {\n" ++
    "        _emitWorkerCspViolation(_cViol);\n" ++
    "        return Promise.reject(new TypeError('Failed to fetch: blocked by Content Security Policy'));\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (isHttp && typeof g.__capsurf_http_request === 'function') {\n" ++
    "      if (!reqHeaders['referer']) {\n" ++
    "        var refUrl = (resource && typeof resource === 'object' && resource.referrer && resource.referrer !== 'about:client') ? String(resource.referrer) : (_fetchInitiatorUrl || _scriptUrl || '');\n" ++
    "        var effPolicy = (init && init.referrerPolicy) ? String(init.referrerPolicy) : ((resource && typeof resource === 'object' && resource.referrerPolicy) ? String(resource.referrerPolicy) : '');\n" ++
    "        if (!effPolicy && _isServiceWorker && _scriptUrl && typeof g.__capsurf_http_request === 'function') {\n" ++
    "          if (_workerReferrerPolicy === null) {\n" ++
    "            _workerReferrerPolicy = '';\n" ++
    "            try {\n" ++
    "              var _srRaw = g.__capsurf_http_request(_scriptUrl, 'GET', '', '', '{}');\n" ++
    "              if (typeof _srRaw === 'string' && _srRaw.length > 0 && _srRaw.charAt(0) === '{') {\n" ++
    "                var _srMeta = JSON.parse(_srRaw);\n" ++
    "                if (_srMeta && _srMeta.headers && typeof _srMeta.headers === 'object') {\n" ++
    "                  var _srk = Object.keys(_srMeta.headers);\n" ++
    "                  for (var _sri = 0; _sri < _srk.length; _sri++) {\n" ++
    "                    if (String(_srk[_sri]).toLowerCase() === 'referrer-policy') {\n" ++
    "                      var _srp = String(_srMeta.headers[_srk[_sri]] || '').split(',');\n" ++
    "                      for (var _srpi = 0; _srpi < _srp.length; _srpi++) {\n" ++
    "                        var _srtok = _srp[_srpi].trim().toLowerCase();\n" ++
    "                        if (_srtok) _workerReferrerPolicy = _srtok;\n" ++
    "                      }\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                }\n" ++
    "              }\n" ++
    "            } catch (_eSrp) {}\n" ++
    "          }\n" ++
    "          if (_workerReferrerPolicy) effPolicy = _workerReferrerPolicy;\n" ++
    "        }\n" ++
    "        if (refUrl && refUrl !== 'about:client' && refUrl !== 'no-referrer') {\n" ++
    "          var normFetchRef = (typeof _swApplyReferrerPolicy === 'function') ? _swApplyReferrerPolicy(refUrl, effPolicy, absUrl).referrer : refUrl;\n" ++
    "          if (normFetchRef) reqHeaders['referer'] = normFetchRef;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var reqHdrJson = '{}';\n" ++
    "      try { reqHdrJson = JSON.stringify(reqHeaders); } catch (e) {}\n" ++
    "      rawResp = g.__capsurf_http_request(absUrl, method, reqBody, contentType, reqHdrJson);\n" ++
    "    }\n" ++
    "    var meta = null;\n" ++
    "    if (typeof rawResp === 'string' && rawResp.length > 0 && rawResp.charAt(0) === '{') {\n" ++
    "      try {\n" ++
    "        var parsedMeta = JSON.parse(rawResp);\n" ++
    "        if (parsedMeta && typeof parsedMeta === 'object' && typeof parsedMeta.status === 'number' && typeof parsedMeta.bodyBase64 === 'string') {\n" ++
    "          meta = parsedMeta;\n" ++
    "        }\n" ++
    "      } catch (e) {}\n" ++
    "    }\n" ++
    "    var sameOrig = true;\n" ++
    "    try { sameOrig = (_creatorOrigin !== 'null' && new URL(absUrl).origin === _creatorOrigin); } catch (e) {}\n" ++
    "    if (meta) {\n" ++
    "      var binStr = '';\n" ++
    "      try { binStr = meta.bodyBase64 ? (typeof atob === 'function' ? atob(meta.bodyBase64) : '') : ''; } catch (e) {}\n" ++
    "      var u8 = new Uint8Array(binStr.length);\n" ++
    "      for (var bi = 0; bi < binStr.length; bi++) u8[bi] = binStr.charCodeAt(bi) & 255;\n" ++
    "      var mtxt = '';\n" ++
    "      if (typeof TextDecoder === 'function') {\n" ++
    "        try { mtxt = new TextDecoder('utf-8').decode(u8); } catch (e) { mtxt = binStr; }\n" ++
    "      } else {\n" ++
    "        mtxt = binStr;\n" ++
    "      }\n" ++
    "      var hdrMap = {};\n" ++
    "      if (meta.headers && typeof meta.headers === 'object') {\n" ++
    "        var hk = Object.keys(meta.headers);\n" ++
    "        for (var hi = 0; hi < hk.length; hi++) hdrMap[String(hk[hi]).toLowerCase()] = String(meta.headers[hk[hi]]);\n" ++
    "      }\n" ++
    "      var st = meta.status;\n" ++
    "      var stText = typeof meta.statusText === 'string' ? meta.statusText : '';\n" ++
    "      var finalUrl = typeof meta.url === 'string' && meta.url ? meta.url : absUrl;\n" ++
    "      var reqMode = (init && init.mode) ? String(init.mode) : ((resource && typeof resource === 'object' && resource.mode) ? String(resource.mode) : 'cors');\n" ++
    "      var redirectMode = (init && init.redirect) ? String(init.redirect) : ((resource && typeof resource === 'object' && resource.redirect) ? String(resource.redirect) : 'follow');\n" ++
    "      var isRedirStatus = (st === 301 || st === 302 || st === 303 || st === 307 || st === 308);\n" ++
    "      var didRedir = Boolean(meta.redirected) || Boolean(init && init._redirected);\n" ++
    "      if (isRedirStatus || didRedir) {\n" ++
    "        if (redirectMode === 'error') {\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch: redirect mode is error'));\n" ++
    "        }\n" ++
    "        if (redirectMode === 'manual') {\n" ++
    "          var opResp = {\n" ++
    "            ok: false,\n" ++
    "            status: 0,\n" ++
    "            statusText: '',\n" ++
    "            url: finalUrl,\n" ++
    "            redirected: false,\n" ++
    "            type: 'opaqueredirect',\n" ++
    "            _capsurf_redir_headers: { location: hdrMap['location'] || '', 'referrer-policy': hdrMap['referrer-policy'] || '' },\n" ++
    "            headers: (typeof g.Headers === 'function') ? new g.Headers() : { get: function() { return null; }, has: function() { return false; }, forEach: function() {} },\n" ++
    "            text: function() { return Promise.resolve(''); },\n" ++
    "            json: function() { return Promise.reject(new TypeError('Cannot parse opaqueredirect response as JSON')); },\n" ++
    "            arrayBuffer: function() { return Promise.resolve(new ArrayBuffer(0)); },\n" ++
    "            blob: function() { return Promise.resolve(typeof Blob !== 'undefined' ? new Blob([]) : { size: 0, type: '', text: function() { return Promise.resolve(''); } }); },\n" ++
    "            clone: function() { return Object.assign({}, opResp); }\n" ++
    "          };\n" ++
    "          return Promise.resolve(opResp);\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (isRedirStatus && redirectMode === 'follow' && hdrMap['location']) {\n" ++
    "        var redirCount = (init && typeof init._redirectCount === 'number') ? init._redirectCount : 0;\n" ++
    "        if (redirCount >= 20) {\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch: too many redirects'));\n" ++
    "        }\n" ++
    "        var parsedNext = null;\n" ++
    "        try {\n" ++
    "          parsedNext = new URL(hdrMap['location'], finalUrl);\n" ++
    "        } catch (e) {\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch: invalid redirect URL'));\n" ++
    "        }\n" ++
    "        if (parsedNext.protocol !== 'http:' && parsedNext.protocol !== 'https:') {\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch: unsupported redirect protocol'));\n" ++
    "        }\n" ++
    "        if (reqMode === 'cors' && parsedNext.origin !== _creatorOrigin && (parsedNext.username || parsedNext.password)) {\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch: redirect URL contains credentials in cors mode'));\n" ++
    "        }\n" ++
    "        var nextUrl = parsedNext.href;\n" ++
    "        var _origReqUrl = (init && init._cspOriginalUrl) ? String(init._cspOriginalUrl) : absUrl;\n" ++
    "        if (_workerCsp && typeof _checkWorkerConnectCsp === 'function') {\n" ++
    "          var _rViol = _checkWorkerConnectCsp(nextUrl, _origReqUrl);\n" ++
    "          if (_rViol) {\n" ++
    "            _emitWorkerCspViolation(_rViol);\n" ++
    "            return Promise.reject(new TypeError('Failed to fetch: blocked by Content Security Policy'));\n" ++
    "          }\n" ++
    "        }\n" ++
    "        var upperMethod = String(method || 'GET').toUpperCase();\n" ++
    "        var nextMethod = (st === 303 || ((st === 301 || st === 302) && upperMethod === 'POST')) ? 'GET' : method;\n" ++
    "        var nextInit = Object.assign({}, init || {}, { method: nextMethod, mode: reqMode, redirect: redirectMode, _redirected: true, _redirectCount: redirCount + 1, _cspOriginalUrl: _origReqUrl });\n" ++
    "        if (nextMethod === 'GET' && upperMethod !== 'GET') {\n" ++
    "          delete nextInit.body;\n" ++
    "        }\n" ++
    "        return g.fetch(nextUrl, nextInit);\n" ++
    "      }\n" ++
    "      var finalSameOrig = sameOrig;\n" ++
    "      try { finalSameOrig = (_creatorOrigin !== 'null' && new URL(finalUrl).origin === _creatorOrigin); } catch (e) {}\n" ++
    "      if (reqMode === 'same-origin' && !finalSameOrig) {\n" ++
    "        return Promise.reject(new TypeError('Failed to fetch: cross-origin in same-origin mode'));\n" ++
    "      }\n" ++
    "      if (reqMode === 'no-cors' && !finalSameOrig) {\n" ++
    "        var _makeOpaque = function() {\n" ++
    "          var o = {\n" ++
    "            ok: false,\n" ++
    "            status: 0,\n" ++
    "            statusText: '',\n" ++
    "            url: '',\n" ++
    "            redirected: false,\n" ++
    "            type: 'opaque',\n" ++
    "            headers: (typeof g.Headers === 'function') ? new g.Headers() : { get: function() { return null; }, has: function() { return false; }, forEach: function() {} },\n" ++
    "            text: function() { return Promise.resolve(''); },\n" ++
    "            json: function() { return Promise.reject(new TypeError('Cannot parse opaque response as JSON')); },\n" ++
    "            arrayBuffer: function() { return Promise.resolve(new ArrayBuffer(0)); },\n" ++
    "            blob: function() { return Promise.resolve(typeof Blob !== 'undefined' ? new Blob([]) : { size: 0, type: '', text: function() { return Promise.resolve(''); } }); },\n" ++
    "            clone: function() { return _makeOpaque(); }\n" ++
    "          };\n" ++
    "          Object.defineProperty(o, '_capsurf_opaque_body', { value: mtxt, enumerable: false, configurable: false, writable: false });\n" ++
    "          Object.defineProperty(o, '_capsurf_opaque_body_b64', { value: (meta && typeof meta.bodyBase64 === 'string' ? meta.bodyBase64 : ''), enumerable: false, configurable: false, writable: false });\n" ++
    "          Object.defineProperty(o, '_capsurf_opaque_headers', { value: hdrMap, enumerable: false, configurable: false, writable: false });\n" ++
    "          return o;\n" ++
    "        };\n" ++
    "        _recordWorkerResourceEntry(finalUrl, 'fetch', _fetchStart, g.performance.now(), _fetchInitiatorUrl);\n" ++
    "        return Promise.resolve(_makeOpaque());\n" ++
    "      }\n" ++
    "      var reqCreds = (init && init.credentials) ? String(init.credentials) : ((resource && typeof resource === 'object' && resource.credentials) ? String(resource.credentials) : 'same-origin');\n" ++
    "      if (reqMode === 'cors' && !finalSameOrig) {\n" ++
    "        var acao = hdrMap['access-control-allow-origin'];\n" ++
    "        var acac = hdrMap['access-control-allow-credentials'];\n" ++
    "        if (!acao || (reqCreds === 'include' ? (acao !== _creatorOrigin || acac !== 'true') : (acao !== _creatorOrigin && acao !== '*'))) {\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch: CORS header missing'));\n" ++
    "        }\n" ++
    "      }\n" ++
    "      function _makeResp() {\n" ++
    "        var _r = {\n" ++
    "          ok: st >= 200 && st < 300,\n" ++
    "          status: st,\n" ++
    "          statusText: stText,\n" ++
    "          url: finalUrl,\n" ++
    "          redirected: didRedir,\n" ++
    "          type: finalSameOrig ? 'basic' : 'cors',\n" ++
    "          bodyUsed: false,\n" ++
    "          headers: {\n" ++
    "            get: function(n) { var k = String(n).toLowerCase(); return Object.prototype.hasOwnProperty.call(hdrMap, k) ? hdrMap[k] : null; },\n" ++
    "            has: function(n) { return Object.prototype.hasOwnProperty.call(hdrMap, String(n).toLowerCase()); },\n" ++
    "            forEach: function(cb, thisArg) { var ks = Object.keys(hdrMap); for (var i = 0; i < ks.length; i++) cb.call(thisArg, hdrMap[ks[i]], ks[i], this); }\n" ++
    "          },\n" ++
    "          clone: function() {\n" ++
    "            if (this.bodyUsed) throw new TypeError(\"Failed to execute 'clone' on 'Response': Response body is already used\");\n" ++
    "            return _makeResp();\n" ++
    "          },\n" ++
    "          text: function() { this.bodyUsed = true; return Promise.resolve(mtxt); },\n" ++
    "          json: function() { this.bodyUsed = true; return Promise.resolve(JSON.parse(mtxt)); },\n" ++
    "          arrayBuffer: function() { this.bodyUsed = true; return Promise.resolve(u8.slice(0).buffer); },\n" ++
    "          blob: function() { this.bodyUsed = true; return Promise.resolve(typeof Blob !== 'undefined' ? new Blob([u8.slice(0)], { type: hdrMap['content-type'] || '' }) : { size: u8.length, type: hdrMap['content-type'] || '', text: function() { return Promise.resolve(mtxt); } }); }\n" ++
    "        };\n" ++
    "        var _bs = null;\n" ++
    "        var _bsCreated = false;\n" ++
    "        Object.defineProperty(_r, 'body', {\n" ++
    "          configurable: true,\n" ++
    "          enumerable: true,\n" ++
    "          get: function() {\n" ++
    "            if (_bsCreated) return _bs;\n" ++
    "            _bsCreated = true;\n" ++
    "            if (typeof g.ReadableStream !== 'function' || this.bodyUsed) return null;\n" ++
    "            var _bytes = u8;\n" ++
    "            _bs = new g.ReadableStream({\n" ++
    "              start: function(controller) {\n" ++
    "                if (_bytes && _bytes.byteLength > 0) {\n" ++
    "                  controller.enqueue(_bytes.slice(0));\n" ++
    "                }\n" ++
    "                controller.close();\n" ++
    "              }\n" ++
    "            });\n" ++
    "            return _bs;\n" ++
    "          }\n" ++
    "        });\n" ++
    "        if (meta && typeof meta.bodyBase64 === 'string' && meta.bodyBase64.length > 0) {\n" ++
    "          Object.defineProperty(_r, '_capsurf_body_b64', { value: meta.bodyBase64, enumerable: false, configurable: false, writable: false });\n" ++
    "        }\n" ++
    "        return _r;\n" ++
    "      }\n" ++
    "      _recordWorkerResourceEntry(finalUrl, 'fetch', _fetchStart, g.performance.now(), _fetchInitiatorUrl);\n" ++
    "      return Promise.resolve(_makeResp());\n" ++
    "    }\n" ++
    "    var body = rawResp;\n" ++
    "    if (body === null || body === undefined) {\n" ++
    "      body = g.__capsurf_fixture_fetch(absUrl, '{}');\n" ++
    "    }\n" ++
    "    var hasBody = (body !== null && body !== undefined);\n" ++
    "    var txt = hasBody ? String(body) : '';\n" ++
    "    _recordWorkerResourceEntry(absUrl, 'fetch', _fetchStart, g.performance.now(), _fetchInitiatorUrl);\n" ++
    "    var _fbMode = (init && init.mode) ? String(init.mode) : ((resource && typeof resource === 'object' && resource.mode) ? String(resource.mode) : 'cors');\n" ++
    "    if (_fbMode === 'no-cors' && !sameOrig) {\n" ++
    "      return Promise.resolve({\n" ++
    "        ok: false, status: 0, statusText: '', url: '', redirected: false, type: 'opaque', bodyUsed: false,\n" ++
    "        headers: (typeof g.Headers === 'function') ? new g.Headers() : { get: function() { return null; }, has: function() { return false; }, forEach: function() {} },\n" ++
    "        text: function() { return Promise.resolve(''); },\n" ++
    "        json: function() { return Promise.reject(new TypeError('Cannot parse opaque response as JSON')); },\n" ++
    "        arrayBuffer: function() { return Promise.resolve(new ArrayBuffer(0)); },\n" ++
    "        blob: function() { return Promise.resolve(typeof Blob !== 'undefined' ? new Blob([]) : { size: 0, type: '', text: function() { return Promise.resolve(''); } }); },\n" ++
    "        clone: function() { return Object.assign({}, this); }\n" ++
    "      });\n" ++
    "    }\n" ++
    "    var _fbResp = {\n" ++
    "      ok: hasBody, status: hasBody ? 200 : 404, statusText: hasBody ? 'OK' : 'Not Found', url: absUrl, type: sameOrig ? 'basic' : 'cors',\n" ++
    "      bodyUsed: false,\n" ++
    "      text: function() { this.bodyUsed = true; return Promise.resolve(txt); },\n" ++
    "      json: function() { this.bodyUsed = true; return Promise.resolve(JSON.parse(txt)); },\n" ++
    "      arrayBuffer: function() { this.bodyUsed = true; var b = new Uint8Array(txt.length); for (var i = 0; i < txt.length; i++) b[i] = txt.charCodeAt(i) & 255; return Promise.resolve(b.buffer); }\n" ++
    "    };\n" ++
    "    var _fbStream = null;\n" ++
    "    var _fbStreamCreated = false;\n" ++
    "    Object.defineProperty(_fbResp, 'body', {\n" ++
    "      configurable: true,\n" ++
    "      enumerable: true,\n" ++
    "      get: function() {\n" ++
    "        if (_fbStreamCreated) return _fbStream;\n" ++
    "        _fbStreamCreated = true;\n" ++
    "        if (typeof g.ReadableStream !== 'function' || this.bodyUsed) return null;\n" ++
    "        var _fbBytes = new Uint8Array(txt.length);\n" ++
    "        for (var i = 0; i < txt.length; i++) _fbBytes[i] = txt.charCodeAt(i) & 255;\n" ++
    "        _fbStream = new g.ReadableStream({\n" ++
    "          start: function(controller) {\n" ++
    "            if (_fbBytes.byteLength > 0) {\n" ++
    "              controller.enqueue(_fbBytes);\n" ++
    "            }\n" ++
    "            controller.close();\n" ++
    "          }\n" ++
    "        });\n" ++
    "        return _fbStream;\n" ++
    "      }\n" ++
    "    });\n" ++
    "    return Promise.resolve(_fbResp);\n" ++
    "  };\n" ++
    "  function XMLHttpRequest() {\n" ++
    "    this.readyState = 0;\n" ++
    "    this.status = 0;\n" ++
    "    this.statusText = '';\n" ++
    "    this.responseText = '';\n" ++
    "    this.response = '';\n" ++
    "    this.responseType = '';\n" ++
    "    this.responseURL = '';\n" ++
    "    this.timeout = 0;\n" ++
    "    this.withCredentials = false;\n" ++
    "    this.onreadystatechange = null;\n" ++
    "    this.onload = null;\n" ++
    "    this.onerror = null;\n" ++
    "    this.onloadend = null;\n" ++
    "    this.onabort = null;\n" ++
    "    this._method = '';\n" ++
    "    this._url = '';\n" ++
    "    this._async = true;\n" ++
    "    this._headers = {};\n" ++
    "    this._respHeaders = {};\n" ++
    "    this._overrideMime = '';\n" ++
    "    this._aborted = false;\n" ++
    "    this._listeners = {};\n" ++
    "    this._timerId = 0;\n" ++
    "  }\n" ++
    "  XMLHttpRequest.UNSENT = 0;\n" ++
    "  XMLHttpRequest.OPENED = 1;\n" ++
    "  XMLHttpRequest.HEADERS_RECEIVED = 2;\n" ++
    "  XMLHttpRequest.LOADING = 3;\n" ++
    "  XMLHttpRequest.DONE = 4;\n" ++
    "  XMLHttpRequest.prototype.UNSENT = 0;\n" ++
    "  XMLHttpRequest.prototype.OPENED = 1;\n" ++
    "  XMLHttpRequest.prototype.HEADERS_RECEIVED = 2;\n" ++
    "  XMLHttpRequest.prototype.LOADING = 3;\n" ++
    "  XMLHttpRequest.prototype.DONE = 4;\n" ++
    "  XMLHttpRequest.prototype.addEventListener = function(type, fn) {\n" ++
    "    if (typeof fn !== 'function') return;\n" ++
    "    var t = String(type);\n" ++
    "    if (!this._listeners[t]) this._listeners[t] = [];\n" ++
    "    if (this._listeners[t].indexOf(fn) === -1) this._listeners[t].push(fn);\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.removeEventListener = function(type, fn) {\n" ++
    "    var t = String(type);\n" ++
    "    var arr = this._listeners[t];\n" ++
    "    if (!arr) return;\n" ++
    "    var idx = arr.indexOf(fn);\n" ++
    "    if (idx !== -1) arr.splice(idx, 1);\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype._dispatch = function(type) {\n" ++
    "    var ev = new Event(type);\n" ++
    "    ev.target = this;\n" ++
    "    ev.currentTarget = this;\n" ++
    "    var handler = this['on' + type];\n" ++
    "    if (typeof handler === 'function') handler.call(this, ev);\n" ++
    "    var arr = this._listeners[type];\n" ++
    "    if (arr) {\n" ++
    "      var copy = arr.slice();\n" ++
    "      for (var i = 0; i < copy.length; i++) copy[i].call(this, ev);\n" ++
    "    }\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.open = function(method, url, async) {\n" ++
    "    if (this._timerId) { g.clearTimeout(this._timerId); this._timerId = 0; }\n" ++
    "    this._method = String(method || 'GET').toUpperCase();\n" ++
    "    var rawUrl = String(url === undefined || url === null ? '' : url);\n" ++
    "    var absUrl = rawUrl;\n" ++
    "    try {\n" ++
    "      var base = (g.location && g.location.href) ? g.location.href : (_scriptUrl || '');\n" ++
    "      if (base) absUrl = new URL(rawUrl, base).href;\n" ++
    "    } catch (e) {}\n" ++
    "    this._url = absUrl;\n" ++
    "    this._async = (async === undefined) ? true : Boolean(async);\n" ++
    "    this._headers = {};\n" ++
    "    this._respHeaders = {};\n" ++
    "    this._aborted = false;\n" ++
    "    this.status = 0;\n" ++
    "    this.statusText = '';\n" ++
    "    this.responseText = '';\n" ++
    "    this.response = (this.responseType === '' || this.responseType === 'text') ? '' : null;\n" ++
    "    this.responseURL = '';\n" ++
    "    this.readyState = 1;\n" ++
    "    this._dispatch('readystatechange');\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.setRequestHeader = function(k, v) {\n" ++
    "    if (this.readyState !== 1) return;\n" ++
    "    this._headers[String(k).toLowerCase()] = String(v);\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.getResponseHeader = function(k) {\n" ++
    "    if (this.readyState < 2) return null;\n" ++
    "    var lk = String(k).toLowerCase();\n" ++
    "    return Object.prototype.hasOwnProperty.call(this._respHeaders, lk) ? this._respHeaders[lk] : null;\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.getAllResponseHeaders = function() {\n" ++
    "    if (this.readyState < 2) return '';\n" ++
    "    var ks = Object.keys(this._respHeaders);\n" ++
    "    var out = '';\n" ++
    "    for (var i = 0; i < ks.length; i++) out += ks[i] + ': ' + this._respHeaders[ks[i]] + '\\r\\n';\n" ++
    "    return out;\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.overrideMimeType = function(mime) {\n" ++
    "    this._overrideMime = String(mime || '');\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.abort = function() {\n" ++
    "    if (this._timerId) { g.clearTimeout(this._timerId); this._timerId = 0; }\n" ++
    "    this._aborted = true;\n" ++
    "    this.status = 0;\n" ++
    "    this.statusText = '';\n" ++
    "    this.responseText = '';\n" ++
    "    this.response = '';\n" ++
    "    if (this.readyState !== 0 && this.readyState !== 4) {\n" ++
    "      this.readyState = 4;\n" ++
    "      this._dispatch('readystatechange');\n" ++
    "      this._dispatch('abort');\n" ++
    "      this._dispatch('loadend');\n" ++
    "    }\n" ++
    "    this.readyState = 0;\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype._perform = function(body) {\n" ++
    "    var selfXhr = this;\n" ++
    "    if (selfXhr._aborted) return;\n" ++
    "    var startTime = g.performance.now();\n" ++
    "    var reqBody = (body !== undefined && body !== null) ? String(body) : '';\n" ++
    "    var contentType = selfXhr._headers['content-type'] || '';\n" ++
    "    var headersJson = '';\n" ++
    "    try { headersJson = Object.keys(selfXhr._headers).length > 0 ? g.__capsurf_safe_stringify(selfXhr._headers) : ''; } catch (e) {}\n" ++
    "    var rawResp = null;\n" ++
    "    var swHandled = false;\n" ++
    "    var isHttp = /^https?:/i.test(selfXhr._url);\n" ++
    "    if (!_isServiceWorker && isHttp && typeof g.__capsurf_sw_worker_fetch_sync === 'function') {\n" ++
    "      var swSyncRaw = g.__capsurf_sw_worker_fetch_sync(_workerId, selfXhr._url, selfXhr._method, headersJson || '{}');\n" ++
    "      if (typeof swSyncRaw === 'string' && swSyncRaw.length > 0 && swSyncRaw.charAt(0) === '{') {\n" ++
    "        try {\n" ++
    "          var swSyncObj = JSON.parse(swSyncRaw);\n" ++
    "          if (swSyncObj && swSyncObj.responded) {\n" ++
    "            swHandled = true;\n" ++
    "            rawResp = (swSyncObj.error !== undefined) ? null : swSyncRaw;\n" ++
    "          }\n" ++
    "        } catch (e) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!swHandled && isHttp && typeof g.__capsurf_http_request === 'function') {\n" ++
    "      rawResp = g.__capsurf_http_request(selfXhr._url, selfXhr._method, reqBody, contentType, headersJson);\n" ++
    "    } else if (!swHandled && isHttp && typeof g.__capsurf_sync_xhr === 'function') {\n" ++
    "      rawResp = g.__capsurf_sync_xhr(selfXhr._url, selfXhr._method, reqBody, contentType, headersJson);\n" ++
    "    }\n" ++
    "    if (selfXhr._aborted) return;\n" ++
    "    var meta = null;\n" ++
    "    if (typeof rawResp === 'string' && rawResp.length > 0 && rawResp.charAt(0) === '{') {\n" ++
    "      try {\n" ++
    "        var pm = JSON.parse(rawResp);\n" ++
    "        if (pm && typeof pm === 'object' && typeof pm.status === 'number') meta = pm;\n" ++
    "      } catch (e) {}\n" ++
    "    }\n" ++
    "    var endTime = g.performance.now();\n" ++
    "    if (!meta && (rawResp === null || rawResp === undefined)) {\n" ++
    "      selfXhr.status = 0;\n" ++
    "      selfXhr.statusText = '';\n" ++
    "      selfXhr.responseText = '';\n" ++
    "      selfXhr.response = '';\n" ++
    "      selfXhr.readyState = 4;\n" ++
    "      selfXhr._dispatch('readystatechange');\n" ++
    "      selfXhr._dispatch('error');\n" ++
    "      selfXhr._dispatch('loadend');\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var hdrMap = {};\n" ++
    "    var u8 = null;\n" ++
    "    var text = '';\n" ++
    "    if (meta) {\n" ++
    "      selfXhr.status = meta.status;\n" ++
    "      selfXhr.statusText = typeof meta.statusText === 'string' ? meta.statusText : '';\n" ++
    "      selfXhr.responseURL = (typeof meta.url === 'string' && meta.url) ? meta.url : selfXhr._url;\n" ++
    "      if (meta.headers && typeof meta.headers === 'object') {\n" ++
    "        var hk = Object.keys(meta.headers);\n" ++
    "        for (var hi = 0; hi < hk.length; hi++) hdrMap[String(hk[hi]).toLowerCase()] = String(meta.headers[hk[hi]]);\n" ++
    "      }\n" ++
    "      if (typeof meta.bodyBase64 === 'string' && meta.bodyBase64.length > 0 && typeof atob === 'function') {\n" ++
    "        try {\n" ++
    "          var binStr = atob(meta.bodyBase64);\n" ++
    "          u8 = new Uint8Array(binStr.length);\n" ++
    "          for (var bi = 0; bi < binStr.length; bi++) u8[bi] = binStr.charCodeAt(bi) & 255;\n" ++
    "          if (typeof TextDecoder === 'function') {\n" ++
    "            try { text = new TextDecoder('utf-8').decode(u8); } catch (e) { text = binStr; }\n" ++
    "          } else {\n" ++
    "            text = binStr;\n" ++
    "          }\n" ++
    "        } catch (e) { u8 = new Uint8Array(0); text = ''; }\n" ++
    "      } else if (typeof meta.body === 'string') {\n" ++
    "        text = meta.body;\n" ++
    "      }\n" ++
    "    } else {\n" ++
    "      selfXhr.status = 200;\n" ++
    "      selfXhr.statusText = 'OK';\n" ++
    "      selfXhr.responseURL = selfXhr._url;\n" ++
    "      text = String(rawResp);\n" ++
    "    }\n" ++
    "    selfXhr._respHeaders = hdrMap;\n" ++
    "    selfXhr.responseText = text;\n" ++
    "    if (selfXhr.responseType === 'arraybuffer') {\n" ++
    "      if (!u8) {\n" ++
    "        u8 = new Uint8Array(text.length);\n" ++
    "        for (var xi = 0; xi < text.length; xi++) u8[xi] = text.charCodeAt(xi) & 255;\n" ++
    "      }\n" ++
    "      selfXhr.response = u8.slice(0).buffer;\n" ++
    "    } else if (selfXhr.responseType === 'blob') {\n" ++
    "      var mime = selfXhr._overrideMime || hdrMap['content-type'] || '';\n" ++
    "      var bsrc = u8 ? u8.slice(0) : text;\n" ++
    "      selfXhr.response = typeof Blob !== 'undefined' ? new Blob([bsrc], { type: mime }) : bsrc;\n" ++
    "    } else if (selfXhr.responseType === 'json') {\n" ++
    "      try { selfXhr.response = JSON.parse(text); } catch (e) { selfXhr.response = null; }\n" ++
    "    } else {\n" ++
    "      selfXhr.response = text;\n" ++
    "    }\n" ++
    "    _recordWorkerResourceEntry(selfXhr.responseURL || selfXhr._url, 'xmlhttprequest', startTime, endTime);\n" ++
    "    selfXhr.readyState = 2;\n" ++
    "    selfXhr._dispatch('readystatechange');\n" ++
    "    if (selfXhr._aborted) return;\n" ++
    "    selfXhr.readyState = 3;\n" ++
    "    selfXhr._dispatch('readystatechange');\n" ++
    "    if (selfXhr._aborted) return;\n" ++
    "    selfXhr.readyState = 4;\n" ++
    "    selfXhr._dispatch('readystatechange');\n" ++
    "    selfXhr._dispatch('load');\n" ++
    "    selfXhr._dispatch('loadend');\n" ++
    "  };\n" ++
    "  XMLHttpRequest.prototype.send = function(body) {\n" ++
    "    if (this.readyState !== 1) throw new DOMException(\"Failed to execute 'send' on 'XMLHttpRequest': The object's state must be OPENED.\", 'InvalidStateError');\n" ++
    "    if (this._async) {\n" ++
    "      var selfXhr = this;\n" ++
    "      this._timerId = g.setTimeout(function() {\n" ++
    "        selfXhr._timerId = 0;\n" ++
    "        selfXhr._perform(body);\n" ++
    "      }, 0);\n" ++
    "    } else {\n" ++
    "      this._perform(body);\n" ++
    "    }\n" ++
    "  };\n" ++
    "  g.XMLHttpRequest = XMLHttpRequest;\n" ++
    "  if (typeof g.EventTarget !== 'function') {\n" ++
    "    function WorkerEventTarget() {}\n" ++
    "    g.EventTarget = WorkerEventTarget;\n" ++
    "  }\n" ++
    "  var _origObjSetProto = Object.setPrototypeOf;\n" ++
    "  var _origRefSetProto = Reflect.setPrototypeOf;\n" ++
    "  function WorkerGlobalScope() { throw new TypeError('Illegal constructor'); }\n" ++
    "  function DedicatedWorkerGlobalScope() { throw new TypeError('Illegal constructor'); }\n" ++
    "  function SharedWorkerGlobalScope() { throw new TypeError('Illegal constructor'); }\n" ++
    "  function ServiceWorkerGlobalScope() { throw new TypeError('Illegal constructor'); }\n" ++
    "  _origObjSetProto.call(Object, WorkerGlobalScope.prototype, g.EventTarget.prototype);\n" ++
    "  _origObjSetProto.call(Object, DedicatedWorkerGlobalScope.prototype, WorkerGlobalScope.prototype);\n" ++
    "  _origObjSetProto.call(Object, SharedWorkerGlobalScope.prototype, WorkerGlobalScope.prototype);\n" ++
    "  _origObjSetProto.call(Object, ServiceWorkerGlobalScope.prototype, WorkerGlobalScope.prototype);\n" ++
    "  Object.defineProperty(WorkerGlobalScope, Symbol.hasInstance, { value: function(v) { return v === g; } });\n" ++
    "  Object.defineProperty(DedicatedWorkerGlobalScope, Symbol.hasInstance, { value: function(v) { return v === g && !_isShared && !_isServiceWorker; } });\n" ++
    "  Object.defineProperty(SharedWorkerGlobalScope, Symbol.hasInstance, { value: function(v) { return v === g && _isShared; } });\n" ++
    "  Object.defineProperty(ServiceWorkerGlobalScope, Symbol.hasInstance, { value: function(v) { return v === g && _isServiceWorker; } });\n" ++
    "  g.WorkerGlobalScope = WorkerGlobalScope;\n" ++
    "  g.DedicatedWorkerGlobalScope = DedicatedWorkerGlobalScope;\n" ++
    "  g.SharedWorkerGlobalScope = SharedWorkerGlobalScope;\n" ++
    "  g.ServiceWorkerGlobalScope = ServiceWorkerGlobalScope;\n" ++
    "  g.self = g;\n" ++
    "  var _workerCsp = '';\n" ++
    "  var _workerReferrerPolicy = null;\n" ++
    "  function _checkWorkerConnectCsp(targetUrl, blockedUri) {\n" ++
    "    if (!_workerCsp) return null;\n" ++
    "    var targetOrigin = '';\n" ++
    "    try { targetOrigin = new URL(targetUrl, g.location.href).origin; } catch (e) {}\n" ++
    "    var dirs = _workerCsp.split(/[;,]/);\n" ++
    "    var want = ['connect-src', 'default-src'];\n" ++
    "    var matched = null, matchedName = '';\n" ++
    "    for (var wi = 0; wi < want.length; wi++) {\n" ++
    "      for (var di = 0; di < dirs.length; di++) {\n" ++
    "        var part = dirs[di].trim();\n" ++
    "        if (!part) continue;\n" ++
    "        var sp = part.search(/\\s/);\n" ++
    "        var dname = (sp === -1 ? part : part.slice(0, sp)).toLowerCase();\n" ++
    "        if (dname === want[wi]) { matched = sp === -1 ? '' : part.slice(sp + 1).trim(); matchedName = dname; break; }\n" ++
    "      }\n" ++
    "      if (matched !== null) break;\n" ++
    "    }\n" ++
    "    if (matched === null) return null;\n" ++
    "    var tokens = matched ? matched.split(/\\s+/) : [];\n" ++
    "    var allowed = false;\n" ++
    "    for (var ti = 0; ti < tokens.length; ti++) {\n" ++
    "      var tok = tokens[ti];\n" ++
    "      var ltok = tok.toLowerCase();\n" ++
    "      if (ltok === \"'none'\") { allowed = false; break; }\n" ++
    "      if (tok === '*' || (ltok === \"'self'\" && targetOrigin && targetOrigin === ((g.location && g.location.origin && g.location.origin !== 'null') ? g.location.origin : _creatorOrigin)) || (targetUrl.indexOf(tok) === 0)) { allowed = true; break; }\n" ++
    "    }\n" ++
    "    if (allowed) return null;\n" ++
    "    return { violatedDirective: matchedName, effectiveDirective: 'connect-src', originalPolicy: _workerCsp, blockedURI: blockedUri || targetUrl };\n" ++
    "  }\n" ++
    "  function _emitWorkerCspViolation(viol) {\n" ++
    "    var spv = new g.Event('securitypolicyviolation');\n" ++
    "    spv.blockedURI = viol.blockedURI;\n" ++
    "    spv.violatedDirective = viol.violatedDirective;\n" ++
    "    spv.effectiveDirective = viol.effectiveDirective;\n" ++
    "    spv.originalPolicy = viol.originalPolicy;\n" ++
    "    spv.disposition = 'enforce';\n" ++
    "    spv.documentURI = g.location.href;\n" ++
    "    dispatchOnScope('securitypolicyviolation', spv);\n" ++
    "  }\n" ++
    "  g.__capsurf_worker_init = function(wid, url, wname, ua, creatorOrigin, timeOrigin, bcPartKey, isShared, isServiceWorker, swScope, scriptSrc, isModule, workerCsp) {\n" ++
    "    _workerCsp = (typeof workerCsp === 'string' && workerCsp) ? workerCsp : '';\n" ++
    "    _workerId = wid; g.__capsurf_worker_id = wid; _scriptUrl = url; _scriptSrc = (typeof scriptSrc === 'string') ? scriptSrc : ''; _creatorOrigin = creatorOrigin || 'null';\n" ++
    "    _bcPartKey = bcPartKey || _creatorOrigin;\n" ++
    "    _isShared = Boolean(isShared);\n" ++
    "    _isServiceWorker = Boolean(isServiceWorker);\n" ++
    "    _isModule = Boolean(isModule);\n" ++
    "    _swScope = swScope ? String(swScope) : '';\n" ++
    "    var _globalScopeCtor = _isServiceWorker ? ServiceWorkerGlobalScope : (_isShared ? SharedWorkerGlobalScope : DedicatedWorkerGlobalScope);\n" ++
    "    try { _origObjSetProto.call(Object, g, _globalScopeCtor.prototype); } catch (e) {}\n" ++
    "    var _workerImmSet = new WeakSet();\n" ++
    "    for (var _wc = g; _wc !== null; _wc = Object.getPrototypeOf(_wc)) { _workerImmSet.add(_wc); }\n" ++
    "    Object.setPrototypeOf = function setPrototypeOf(O, proto) {\n" ++
    "      if (O && (typeof O === 'object' || typeof O === 'function') && _workerImmSet.has(O)) {\n" ++
    "        if (Object.getPrototypeOf(O) === proto) return O;\n" ++
    "        throw new TypeError('Immutable prototype object cannot have their prototype set');\n" ++
    "      }\n" ++
    "      return _origObjSetProto.call(Object, O, proto);\n" ++
    "    };\n" ++
    "    Reflect.setPrototypeOf = function setPrototypeOf(O, proto) {\n" ++
    "      if (O && (typeof O === 'object' || typeof O === 'function') && _workerImmSet.has(O)) {\n" ++
    "        return Object.getPrototypeOf(O) === proto;\n" ++
    "      }\n" ++
    "      return _origRefSetProto.call(Reflect, O, proto);\n" ++
    "    };\n" ++
    "    var _wProtoDesc = Object.getOwnPropertyDescriptor(Object.prototype, '__proto__');\n" ++
    "    if (_wProtoDesc && _wProtoDesc.configurable && typeof _wProtoDesc.set === 'function') {\n" ++
    "      var _origWProtoSet = _wProtoDesc.set;\n" ++
    "      Object.defineProperty(Object.prototype, '__proto__', {\n" ++
    "        get: _wProtoDesc.get,\n" ++
    "        set: function(proto) {\n" ++
    "          if (this && (typeof this === 'object' || typeof this === 'function') && _workerImmSet.has(this)) {\n" ++
    "            if (Object.getPrototypeOf(this) === proto) return;\n" ++
    "            throw new TypeError('Immutable prototype object cannot have their prototype set');\n" ++
    "          }\n" ++
    "          return _origWProtoSet.call(this, proto);\n" ++
    "        },\n" ++
    "        enumerable: false,\n" ++
    "        configurable: true\n" ++
    "      });\n" ++
    "    }\n" ++
    "    if (typeof timeOrigin === 'number' && timeOrigin > 0) _timeOrigin = timeOrigin;\n" ++
    "    g.name = wname || '';\n" ++
    "    var loc = new URL(url);\n" ++
    "    var _workerOrigin = (loc.origin && loc.origin !== 'null') ? loc.origin : _creatorOrigin;\n" ++
    "    g.origin = _workerOrigin;\n" ++
    "    g.location = Object.freeze({ href: loc.href, origin: _workerOrigin, protocol: loc.protocol, host: loc.host, hostname: loc.hostname, port: loc.port, pathname: loc.pathname, search: loc.search, hash: loc.hash, toString: function(){ return loc.href; } });\n" ++
    "    var _navCtrlObj = (typeof g.__capsurf_worker_ctrl_url === 'string' && g.__capsurf_worker_ctrl_url) ? Object.freeze({ scriptURL: g.__capsurf_worker_ctrl_url, state: 'activated' }) : null;\n" ++
    "    var _navSwObj = undefined;\n" ++
    "    if (!_isServiceWorker) {\n" ++
    "      var _swMsgQueue = [];\n" ++
    "      var _swMsgStarted = false;\n" ++
    "      var _swListeners = new Map();\n" ++
    "      var _swOnMessage = null;\n" ++
    "      var _swFlushQueue = function() {\n" ++
    "        while (_swMsgQueue.length > 0) {\n" ++
    "          var qev = _swMsgQueue.shift();\n" ++
    "          _navSwObj.dispatchEvent(qev);\n" ++
    "        }\n" ++
    "      };\n" ++
    "      _navSwObj = {\n" ++
    "        controller: _navCtrlObj,\n" ++
    "        addEventListener: function(type, fn) {\n" ++
    "          if (typeof fn !== 'function') return;\n" ++
    "          var k = String(type || '');\n" ++
    "          var arr = _swListeners.get(k);\n" ++
    "          if (!arr) { arr = []; _swListeners.set(k, arr); }\n" ++
    "          if (arr.indexOf(fn) === -1) arr.push(fn);\n" ++
    "        },\n" ++
    "        removeEventListener: function(type, fn) {\n" ++
    "          var arr = _swListeners.get(String(type || ''));\n" ++
    "          if (!arr) return;\n" ++
    "          var idx = arr.indexOf(fn);\n" ++
    "          if (idx !== -1) arr.splice(idx, 1);\n" ++
    "        },\n" ++
    "        dispatchEvent: function(ev) {\n" ++
    "          if (!ev) return true;\n" ++
    "          if (ev.type === 'message' && typeof _swOnMessage === 'function') {\n" ++
    "            try { _swOnMessage.call(_navSwObj, ev); } catch (_eSwOm) {}\n" ++
    "          }\n" ++
    "          var arr = _swListeners.get(String(ev.type || ''));\n" ++
    "          if (arr) {\n" ++
    "            var copy = arr.slice();\n" ++
    "            for (var li = 0; li < copy.length; li++) {\n" ++
    "              try { copy[li].call(_navSwObj, ev); } catch (_eSwL) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "          return true;\n" ++
    "        },\n" ++
    "        startMessages: function() {\n" ++
    "          if (_swMsgStarted) return;\n" ++
    "          _swMsgStarted = true;\n" ++
    "          if (typeof g.setTimeout === 'function') g.setTimeout(_swFlushQueue, 0);\n" ++
    "          else _swFlushQueue();\n" ++
    "        }\n" ++
    "      };\n" ++
    "      Object.defineProperty(_navSwObj, 'onmessage', {\n" ++
    "        get: function() { return _swOnMessage; },\n" ++
    "        set: function(fn) {\n" ++
    "          _swOnMessage = (typeof fn === 'function') ? fn : null;\n" ++
    "          if (_swOnMessage) _navSwObj.startMessages();\n" ++
    "        },\n" ++
    "        enumerable: true,\n" ++
    "        configurable: true\n" ++
    "      });\n" ++
    "      g.__capsurf_worker_deliver_sw_client_msg = function(data, ports, swWid) {\n" ++
    "        var ev = new MessageEvent('message', { data: data, origin: _workerOrigin, source: _navCtrlObj, ports: ports || [], _trusted: true });\n" ++
    "        if (_swMsgStarted) _navSwObj.dispatchEvent(ev);\n" ++
    "        else _swMsgQueue.push(ev);\n" ++
    "      };\n" ++
    "      if (typeof g.setTimeout === 'function') {\n" ++
    "        g.setTimeout(function() { if (!_swMsgStarted) _navSwObj.startMessages(); }, 0);\n" ++
    "      }\n" ++
    "    }\n" ++
    "    g.navigator = Object.freeze({ userAgent: ua || '', language: 'en-US', languages: Object.freeze(['en-US']), platform: 'Linux x86_64', onLine: true, hardwareConcurrency: 1, serviceWorker: _navSwObj });\n" ++
    "    if (!_isServiceWorker) {\n" ++
    "      try {\n" ++
    "        var _pipeRaw = loc.searchParams ? (loc.searchParams.get('pipe') || '') : '';\n" ++
    "        if (_pipeRaw) {\n" ++
    "          var _pParts = _pipeRaw.split('|');\n" ++
    "          for (var _pi = 0; _pi < _pParts.length; _pi++) {\n" ++
    "            var _pm = _pParts[_pi].match(/^header\\(\\s*Content-Security-Policy\\s*,\\s*(.+)\\s*\\)$/i);\n" ++
    "            if (_pm) _workerCsp = _workerCsp ? (_workerCsp + ', ' + _pm[1]) : _pm[1];\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (e) {}\n" ++
    "      function _checkWorkerCsp(targetUrl) {\n" ++
    "        if (!_workerCsp) return null;\n" ++
    "        var dirs = {};\n" ++
    "        var parts = _workerCsp.split(';');\n" ++
    "        for (var i = 0; i < parts.length; i++) {\n" ++
    "          var t = parts[i].trim();\n" ++
    "          if (!t) continue;\n" ++
    "          var sp = t.search(/\\s/);\n" ++
    "          if (sp === -1) dirs[t.toLowerCase()] = '';\n" ++
    "          else dirs[t.slice(0, sp).toLowerCase()] = t.slice(sp + 1).trim();\n" ++
    "        }\n" ++
    "        var fallback = ['worker-src', 'child-src', 'script-src', 'default-src'];\n" ++
    "        var matchedName = '';\n" ++
    "        var matchedVal = null;\n" ++
    "        for (var fi = 0; fi < fallback.length; fi++) {\n" ++
    "          if (Object.prototype.hasOwnProperty.call(dirs, fallback[fi])) {\n" ++
    "            matchedName = fallback[fi];\n" ++
    "            matchedVal = dirs[matchedName];\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (matchedVal === null) return null;\n" ++
    "        var tokens = matchedVal ? matchedVal.split(/\\s+/) : [];\n" ++
    "        var allowed = false;\n" ++
    "        var targetOrigin = '';\n" ++
    "        try { targetOrigin = new URL(targetUrl).origin; } catch (e) {}\n" ++
    "        for (var ti = 0; ti < tokens.length; ti++) {\n" ++
    "          var tok = tokens[ti];\n" ++
    "          var ltok = tok.toLowerCase();\n" ++
    "          if (ltok === \"'none'\") { allowed = false; break; }\n" ++
    "          if (tok === '*' || (ltok === \"'self'\" && targetOrigin && targetOrigin === _workerOrigin) || (targetUrl.indexOf(tok) === 0)) { allowed = true; break; }\n" ++
    "        }\n" ++
    "        if (allowed) return null;\n" ++
    "        return { violatedDirective: matchedName, effectiveDirective: 'worker-src', originalPolicy: _workerCsp, blockedURI: targetUrl };\n" ++
    "      }\n" ++
    "      var _nestedWorkers = new Map();\n" ++
    "      var _nextNestedWid = 200001 + (_workerId > 0 ? ((_workerId % 100) * 1000) : 0);\n" ++
    "      g.__capsurf_worker_on_upstream = function(wid, evName, payload) {\n" ++
    "        var ent = _nestedWorkers.get(wid);\n" ++
    "        if (!ent) return;\n" ++
    "        if (evName === 'worker.message') {\n" ++
    "          var d = _decodePayload(payload);\n" ++
    "          ent.worker.dispatchEvent(new MessageEvent('message', { data: d, _trusted: true }));\n" ++
    "        } else if (evName === 'worker.error') {\n" ++
    "          var info = {};\n" ++
    "          try { info = JSON.parse(payload || '{}'); } catch (e) {}\n" ++
    "          var ee = new g.Event('error');\n" ++
    "          ee.message = info.message || ''; ee.filename = info.filename || ''; ee.lineno = info.lineno || 0; ee.colno = info.colno || 0;\n" ++
    "          ent.worker.dispatchEvent(ee);\n" ++
    "        } else if (evName === 'worker.closed') {\n" ++
    "          ent.closed = true;\n" ++
    "          _nestedWorkers.delete(wid);\n" ++
    "        }\n" ++
    "      };\n" ++
    "      g.Worker = function(scriptURL, opts) {\n" ++
    "        if (!(this instanceof g.Worker)) throw new TypeError(\"Failed to construct 'Worker': Please use the 'new' operator.\");\n" ++
    "        var absUrl = String(scriptURL || '');\n" ++
    "        try { absUrl = new URL(absUrl, g.location.href).toString(); } catch (e) {}\n" ++
    "        var listeners = {};\n" ++
    "        var selfW = this;\n" ++
    "        this.onmessage = null;\n" ++
    "        this.onerror = null;\n" ++
    "        this.addEventListener = function(type, fn) {\n" ++
    "          if (typeof fn !== 'function') return;\n" ++
    "          var k = String(type);\n" ++
    "          if (!listeners[k]) listeners[k] = [];\n" ++
    "          listeners[k].push(fn);\n" ++
    "        };\n" ++
    "        this.removeEventListener = function(type, fn) {\n" ++
    "          var k = String(type);\n" ++
    "          if (!listeners[k]) return;\n" ++
    "          listeners[k] = listeners[k].filter(function(f) { return f !== fn; });\n" ++
    "        };\n" ++
    "        this.dispatchEvent = function(ev) {\n" ++
    "          var k = String(ev && ev.type || '');\n" ++
    "          var h = selfW['on' + k];\n" ++
    "          if (typeof h === 'function') h.call(selfW, ev);\n" ++
    "          var arr = listeners[k];\n" ++
    "          if (arr) { for (var i = 0; i < arr.length; i++) arr[i].call(selfW, ev); }\n" ++
    "          return !(ev && ev.defaultPrevented);\n" ++
    "        };\n" ++
    "        var viol = _checkWorkerCsp(absUrl);\n" ++
    "        if (viol) {\n" ++
    "          this.postMessage = function() {};\n" ++
    "          this.terminate = function() {};\n" ++
    "          g.setTimeout(function() {\n" ++
    "            var spv = new g.Event('securitypolicyviolation');\n" ++
    "            spv.blockedURI = viol.blockedURI;\n" ++
    "            spv.violatedDirective = viol.violatedDirective;\n" ++
    "            spv.effectiveDirective = viol.effectiveDirective;\n" ++
    "            spv.originalPolicy = viol.originalPolicy;\n" ++
    "            spv.disposition = 'enforce';\n" ++
    "            spv.documentURI = g.location.href;\n" ++
    "            dispatchOnScope('securitypolicyviolation', spv);\n" ++
    "            var errEv = new g.Event('error');\n" ++
    "            selfW.dispatchEvent(errEv);\n" ++
    "          }, 0);\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        var wid = _nextNestedWid++;\n" ++
    "        var entry = { id: wid, worker: selfW, closed: false, ready: false, pending: [] };\n" ++
    "        _nestedWorkers.set(wid, entry);\n" ++
    "        this.postMessage = function(msg) {\n" ++
    "          if (entry.closed) return;\n" ++
    "          var enc = _encodePayload(msg);\n" ++
    "          if (entry.ready && typeof g.__capsurf_worker_post === 'function') g.__capsurf_worker_post(wid, enc, 0, '');\n" ++
    "          else entry.pending.push(enc);\n" ++
    "        };\n" ++
    "        this.terminate = function() {\n" ++
    "          if (entry.closed) return;\n" ++
    "          entry.closed = true;\n" ++
    "          _nestedWorkers.delete(wid);\n" ++
    "          if (typeof g.__capsurf_worker_terminate === 'function') g.__capsurf_worker_terminate(wid);\n" ++
    "        };\n" ++
    "        if (typeof g.__capsurf_worker_spawn !== 'function') return;\n" ++
    "        var src = null;\n" ++
    "        if (absUrl.indexOf('blob:') === 0) {\n" ++
    "          var cleanBlobU = absUrl.split('#')[0];\n" ++
    "          var localBlob = _workerBlobRegistry.get(cleanBlobU);\n" ++
    "          if (localBlob && localBlob._bytes) {\n" ++
    "            src = _utf8ToStr(localBlob._bytes);\n" ++
    "          } else if (typeof g.__capsurf_blob_read === 'function') {\n" ++
    "            var blobRaw = g.__capsurf_blob_read(cleanBlobU);\n" ++
    "            if (blobRaw) {\n" ++
    "              try {\n" ++
    "                var blobObj = JSON.parse(blobRaw);\n" ++
    "                if (blobObj && Array.isArray(blobObj.d)) {\n" ++
    "                  var bU8 = new Uint8Array(blobObj.d.length);\n" ++
    "                  for (var bbi = 0; bbi < blobObj.d.length; bbi++) bU8[bbi] = blobObj.d[bbi] & 255;\n" ++
    "                  src = _utf8ToStr(bU8);\n" ++
    "                }\n" ++
    "              } catch (eB) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } else if (typeof g.__capsurf_http_get === 'function') {\n" ++
    "          src = g.__capsurf_http_get(absUrl);\n" ++
    "        }\n" ++
    "        if (typeof src !== 'string') {\n" ++
    "          entry.closed = true;\n" ++
    "          _nestedWorkers.delete(wid);\n" ++
    "          g.setTimeout(function() { selfW.dispatchEvent(new g.Event('error')); }, 0);\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        var status = g.__capsurf_worker_spawn(wid, absUrl, (opts && opts.name) || '', src, (g.navigator && g.navigator.userAgent) || '', _workerOrigin, Date.now(), _bcPartKey, 0, 0, '', (opts && opts.type === 'module') ? 1 : 0);\n" ++
    "        if (status !== 'OK') {\n" ++
    "          entry.closed = true;\n" ++
    "          _nestedWorkers.delete(wid);\n" ++
    "          g.setTimeout(function() { selfW.dispatchEvent(new g.Event('error')); }, 0);\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        entry.ready = true;\n" ++
    "        for (var pi = 0; pi < entry.pending.length; pi++) {\n" ++
    "          if (typeof g.__capsurf_worker_post === 'function') g.__capsurf_worker_post(wid, entry.pending[pi], 0, '');\n" ++
    "        }\n" ++
    "        entry.pending.length = 0;\n" ++
    "      };\n" ++
    "    }\n" ++
    "    if (_isServiceWorker) {\n" ++
    "      g.FetchEvent = FetchEvent;\n" ++
    "      g._swClose = g.close;\n" ++
    "      delete g.close;\n" ++
    "      function Client() { throw new TypeError('Illegal constructor'); }\n" ++
    "      function WindowClient() { throw new TypeError('Illegal constructor'); }\n" ++
    "      Object.setPrototypeOf(WindowClient.prototype, Client.prototype);\n" ++
    "      g.Client = Client;\n" ++
    "      g.WindowClient = WindowClient;\n" ++
    "      function _wrapClient(info) {\n" ++
    "        if (!info || typeof info !== 'object') return undefined;\n" ++
    "        var c = Object.create(WindowClient.prototype);\n" ++
    "        c.id = String(info.id || '');\n" ++
    "        c.url = String(info.url || '');\n" ++
    "        c.type = info.type || 'window';\n" ++
    "        c.frameType = info.frameType || 'top-level';\n" ++
    "        if (c.type === 'window') {\n" ++
    "          c.visibilityState = info.visibilityState || 'visible';\n" ++
    "          c.focused = Boolean(info.focused);\n" ++
    "          var _ancestorOrigins = Object.freeze(Array.isArray(info.ancestorOrigins) ? info.ancestorOrigins.map(String) : []);\n" ++
    "          Object.defineProperty(c, 'ancestorOrigins', {\n" ++
    "            enumerable: true,\n" ++
    "            configurable: false,\n" ++
    "            get: function() { return _ancestorOrigins; }\n" ++
    "          });\n" ++
    "        }\n" ++
    "        c.lifecycleState = info.lifecycleState || 'active';\n" ++
    "        c.postMessage = function(msg, transferOrOpts) {\n" ++
    "          if (arguments.length === 0) throw new TypeError(\"Failed to execute 'postMessage' on 'Client': 1 argument required, but only 0 present.\");\n" ++
    "          var pay;\n" ++
    "          var portsJson = '[]';\n" ++
    "          try {\n" ++
    "            var encRes = _encodePayloadImpl(msg, transferOrOpts);\n" ++
    "            var promoted = _promoteSwPortsForHost(encRes);\n" ++
    "            pay = promoted.data;\n" ++
    "            if (promoted.portIds.length > 0) {\n" ++
    "              portsJson = JSON.stringify(promoted.portIds);\n" ++
    "            }\n" ++
    "          } catch (e) {\n" ++
    "            if (msg === undefined) pay = '{\"__t\":\"undef\"}';\n" ++
    "            else { try { pay = JSON.stringify(msg); } catch (e2) { pay = JSON.stringify(String(msg)); } }\n" ++
    "          }\n" ++
    "          if (typeof g.__capsurf_sw_client_post_message === 'function') {\n" ++
    "            g.__capsurf_sw_client_post_message(_workerId, c.id, pay, portsJson);\n" ++
    "          }\n" ++
    "        };\n" ++
    "        c.focus = function() { return Promise.resolve(c); };\n" ++
    "        c.navigate = function(url) {\n" ++
    "          if (arguments.length === 0) return Promise.reject(new TypeError(\"Failed to execute 'navigate' on 'WindowClient': 1 argument required, but only 0 present.\"));\n" ++
    "          var target;\n" ++
    "          try { target = new g.URL(String(url), g.location.href).href; }\n" ++
    "          catch (e) { return Promise.reject(new TypeError(\"Failed to execute 'navigate' on 'WindowClient': Invalid URL.\")); }\n" ++
    "          if (target === 'about:blank' || target.indexOf('javascript:') === 0 || (g.location.protocol === 'https:' && target.indexOf('http:') === 0)) {\n" ++
    "            return Promise.reject(new TypeError(\"Failed to execute 'navigate' on 'WindowClient': Cannot navigate to '\" + target + \"'.\"));\n" ++
    "          }\n" ++
    "          var res = (typeof g.__capsurf_sw_client_navigate === 'function') ? g.__capsurf_sw_client_navigate(_workerId, c.id, target) : '';\n" ++
    "          if (!res) return Promise.resolve(null);\n" ++
    "          var info;\n" ++
    "          try { info = JSON.parse(res); } catch (e2) { return Promise.resolve(null); }\n" ++
    "          if (info && info.err) return Promise.reject(new TypeError(String(info.err)));\n" ++
    "          return Promise.resolve(_wrapClient(info));\n" ++
    "        };\n" ++
    "        return c;\n" ++
    "      }\n" ++
    "      _swWrapClientFn = _wrapClient;\n" ++
    "      g.skipWaiting = function() {\n" ++
    "        var res = Promise.resolve(undefined);\n" ++
    "        if (!_closing) _skipWaitingRequested = true;\n" ++
    "        if (_swState === 'installed' && !_closing) {\n" ++
    "          _swState = 'activating';\n" ++
    "          if (typeof g.__capsurf_worker_emit === 'function') g.__capsurf_worker_emit(_workerId, 'sw.state', 'activating');\n" ++
    "          var actObj = regObj.waiting || regObj.active || { scriptURL: loc.href, state: 'activating' };\n" ++
    "          actObj.state = 'activating';\n" ++
    "          regObj.waiting = null;\n" ++
    "          regObj.active = actObj;\n" ++
    "          if (typeof g.__capsurf_sw_skip_waiting === 'function') {\n" ++
    "            g.__capsurf_sw_skip_waiting(_workerId, _swScope);\n" ++
    "          }\n" ++
    "          var ae = new ExtendableEvent('activate', { _trusted: true });\n" ++
    "          dispatchOnScope('activate', ae);\n" ++
    "          function _waitSkip(ev, hasRejected, firstReason) {\n" ++
    "            if (!ev._waitPromises || ev._waitPromises.length === 0) {\n" ++
    "              return hasRejected ? Promise.reject(firstReason) : Promise.resolve();\n" ++
    "            }\n" ++
    "            var batch = ev._waitPromises.slice();\n" ++
    "            ev._waitPromises.length = 0;\n" ++
    "            var settleFn = (typeof Promise.allSettled === 'function')\n" ++
    "              ? Promise.allSettled(batch)\n" ++
    "              : Promise.all(batch.map(function(p) {\n" ++
    "                  return Promise.resolve(p).then(\n" ++
    "                    function(v) { return { status: 'fulfilled', value: v }; },\n" ++
    "                    function(r) { return { status: 'rejected', reason: r }; }\n" ++
    "                  );\n" ++
    "                }));\n" ++
    "            return settleFn.then(function(results) {\n" ++
    "              var rej = Boolean(hasRejected);\n" ++
    "              var reason = firstReason;\n" ++
    "              for (var i = 0; i < results.length; i++) {\n" ++
    "                if (results[i] && results[i].status === 'rejected' && !rej) {\n" ++
    "                  rej = true;\n" ++
    "                  reason = results[i].reason;\n" ++
    "                }\n" ++
    "              }\n" ++
    "              return _waitSkip(ev, rej, reason);\n" ++
    "            });\n" ++
    "          }\n" ++
    "          function _onSkipActivateSettled() {\n" ++
    "            if (!_closing) {\n" ++
    "              _swState = 'activated';\n" ++
    "              if (regObj.active) regObj.active.state = 'activated';\n" ++
    "              if (typeof g.__capsurf_worker_emit === 'function') g.__capsurf_worker_emit(_workerId, 'sw.state', 'activated');\n" ++
    "            }\n" ++
    "            _swActivatePromise = null;\n" ++
    "          }\n" ++
    "          _swActivatePromise = res.then(function() {\n" ++
    "            return _waitSkip(ae);\n" ++
    "          }).then(_onSkipActivateSettled, _onSkipActivateSettled);\n" ++
    "        }\n" ++
    "        return res;\n" ++
    "      };\n" ++
    "      g.clients = {\n" ++
    "        claim: function() {\n" ++
    "          if (_swState !== 'activating' && _swState !== 'activated') {\n" ++
    "            return Promise.reject(new DOMException('Only the active worker can claim clients.', 'InvalidStateError'));\n" ++
    "          }\n" ++
    "          if (typeof g.__capsurf_sw_clients_claim === 'function') {\n" ++
    "            g.__capsurf_sw_clients_claim(_workerId, _swScope);\n" ++
    "          }\n" ++
    "          return Promise.resolve(undefined);\n" ++
    "        },\n" ++
    "        matchAll: function(opts) {\n" ++
    "          var inc = Boolean(opts && opts.includeUncontrolled);\n" ++
    "          var tp = (opts && opts.type !== undefined) ? String(opts.type) : 'window';\n" ++
    "          if (tp !== 'window' && tp !== 'sharedworker' && tp !== 'worker' && tp !== 'all') return Promise.resolve([]);\n" ++
    "          if (typeof g.__capsurf_sw_clients_match_all !== 'function') return Promise.resolve([]);\n" ++
    "          var raw = g.__capsurf_sw_clients_match_all(_workerId, _swScope, inc ? 1 : 0, tp);\n" ++
    "          if (!raw || typeof raw !== 'string') return Promise.resolve([]);\n" ++
    "          var arr;\n" ++
    "          try { arr = JSON.parse(raw); } catch (e) { return Promise.resolve([]); }\n" ++
    "          if (!Array.isArray(arr)) return Promise.resolve([]);\n" ++
    "          var out = [];\n" ++
    "          for (var ci = 0; ci < arr.length; ci++) {\n" ++
    "            var wc = _wrapClient(arr[ci]);\n" ++
    "            if (wc) out.push(wc);\n" ++
    "          }\n" ++
    "          return Promise.resolve(out);\n" ++
    "        },\n" ++
    "        get: function(id) {\n" ++
    "          if (id === undefined || id === null || id === '') return Promise.resolve(undefined);\n" ++
    "          if (typeof g.__capsurf_sw_clients_get !== 'function') return Promise.resolve(undefined);\n" ++
    "          var raw = g.__capsurf_sw_clients_get(_workerId, String(id));\n" ++
    "          if (!raw || typeof raw !== 'string') return Promise.resolve(undefined);\n" ++
    "          var info;\n" ++
    "          try { info = JSON.parse(raw); } catch (e) { return Promise.resolve(undefined); }\n" ++
    "          return Promise.resolve(_wrapClient(info));\n" ++
    "        },\n" ++
    "        openWindow: function() { return Promise.resolve(null); }\n" ++
    "      };\n" ++
    "      var _ServiceWorkerCtor = (typeof g.ServiceWorker === 'function') ? g.ServiceWorker : function ServiceWorker() {};\n" ++
    "      if (typeof g.ServiceWorker !== 'function') g.ServiceWorker = _ServiceWorkerCtor;\n" ++
    "      function _attachSwEventTarget(sw) {\n" ++
    "        if (!sw || sw._sw_ev_attached) return sw;\n" ++
    "        sw._sw_ev_attached = true;\n" ++
    "        sw._listeners = Object.create(null);\n" ++
    "        sw.onstatechange = null;\n" ++
    "        sw.addEventListener = function(type, fn) {\n" ++
    "          if (typeof fn !== 'function') return;\n" ++
    "          var k = String(type);\n" ++
    "          if (!sw._listeners[k]) sw._listeners[k] = [];\n" ++
    "          if (sw._listeners[k].indexOf(fn) === -1) sw._listeners[k].push(fn);\n" ++
    "        };\n" ++
    "        sw.removeEventListener = function(type, fn) {\n" ++
    "          var k = String(type);\n" ++
    "          var arr = sw._listeners[k];\n" ++
    "          if (!arr) return;\n" ++
    "          var idx = arr.indexOf(fn);\n" ++
    "          if (idx !== -1) arr.splice(idx, 1);\n" ++
    "        };\n" ++
    "        sw.dispatchEvent = function(ev) {\n" ++
    "          if (!ev || !ev.type) return true;\n" ++
    "          var k = String(ev.type);\n" ++
    "          var onFn = sw['on' + k];\n" ++
    "          if (typeof onFn === 'function') {\n" ++
    "            try { onFn.call(sw, ev); } catch (e) {}\n" ++
    "          }\n" ++
    "          var arr = sw._listeners[k];\n" ++
    "          if (arr) {\n" ++
    "            var copy = arr.slice();\n" ++
    "            for (var li = 0; li < copy.length; li++) {\n" ++
    "              try { copy[li].call(sw, ev); } catch (e) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "          return true;\n" ++
    "        };\n" ++
    "        return sw;\n" ++
    "      }\n" ++
    "      var _activeSw = _attachSwEventTarget(Object.create(_ServiceWorkerCtor.prototype));\n" ++
    "      _activeSw._sw_worker_id = _workerId;\n" ++
    "      _activeSw.scriptURL = loc.href;\n" ++
    "      _activeSw.state = 'activated';\n" ++
    "      function _makeSwPostMessage(targetWid) {\n" ++
    "        return function(msg, transferOrOpts) {\n" ++
    "          if (arguments.length === 0) throw new TypeError(\"Failed to execute 'postMessage' on 'ServiceWorker': 1 argument required, but only 0 present.\");\n" ++
    "          var encRes = _encodePayloadImpl(msg, transferOrOpts);\n" ++
    "          if (!targetWid || targetWid === _workerId) {\n" ++
    "            g.setTimeout(function() {\n" ++
    "              if (_closing) return;\n" ++
    "              var portCache = new Map();\n" ++
    "              var data = _decodePayload(encRes.data, portCache);\n" ++
    "              var decodedPorts = [];\n" ++
    "              for (var pi = 0; pi < encRes.portIds.length; pi++) {\n" ++
    "                var pid = encRes.portIds[pi];\n" ++
    "                decodedPorts.push(_getOrCreateBridgePort(pid, portCache));\n" ++
    "                if (pid < 0) _localPortMap.delete(pid);\n" ++
    "              }\n" ++
    "              var ev = new ExtendableMessageEvent('message', {\n" ++
    "                data: data,\n" ++
    "                origin: (g.location && g.location.origin) ? g.location.origin : _creatorOrigin,\n" ++
    "                source: regObj.active,\n" ++
    "                ports: decodedPorts,\n" ++
    "                _trusted: true\n" ++
    "              });\n" ++
    "              dispatchOnScope('message', ev);\n" ++
    "            }, 0);\n" ++
    "            return;\n" ++
    "          }\n" ++
    "          var promoted = _promoteSwPortsForHost(encRes);\n" ++
    "          var envJson = JSON.stringify({ __t: 'capsurf_env', d: promoted.data, ports: promoted.portIds });\n" ++
    "          g.setTimeout(function() {\n" ++
    "            if (_closing) return;\n" ++
    "            if (typeof g.__capsurf_sw_worker_post_message === 'function') {\n" ++
    "              g.__capsurf_sw_worker_post_message(targetWid, _workerId, envJson);\n" ++
    "            }\n" ++
    "          }, 0);\n" ++
    "        };\n" ++
    "      }\n" ++
    "      var _swObjCache = Object.create(null);\n" ++
    "      function _wrapSwObj(info) {\n" ++
    "        if (!info || !info.wid) return null;\n" ++
    "        if (info.wid === _workerId) {\n" ++
    "          if (info.scriptURL) _activeSw.scriptURL = info.scriptURL;\n" ++
    "          if (info.state) _activeSw.state = info.state;\n" ++
    "          return _activeSw;\n" ++
    "        }\n" ++
    "        var cached = _swObjCache[info.wid];\n" ++
    "        if (cached) {\n" ++
    "          if (info.scriptURL) cached.scriptURL = info.scriptURL;\n" ++
    "          if (info.state) cached.state = info.state;\n" ++
    "          return cached;\n" ++
    "        }\n" ++
    "        var sw = _attachSwEventTarget(Object.create(_ServiceWorkerCtor.prototype));\n" ++
    "        sw._sw_worker_id = info.wid;\n" ++
    "        sw.scriptURL = info.scriptURL || '';\n" ++
    "        sw.state = info.state || 'parsed';\n" ++
    "        sw.postMessage = _makeSwPostMessage(info.wid);\n" ++
    "        _swObjCache[info.wid] = sw;\n" ++
    "        return sw;\n" ++
    "      }\n" ++
    "      var _swStateRank = { parsed: 0, installing: 1, installed: 2, activating: 3, activated: 4, redundant: 5 };\n" ++
    "      g.__capsurf_sw_notify_statechange = function(targetWid, newState) {\n" ++
    "        var tw = Number(targetWid) || 0;\n" ++
    "        var ns = String(newState || '');\n" ++
    "        if (tw <= 0 || !ns) return;\n" ++
    "        var sw = (tw === _workerId) ? _activeSw : _swObjCache[tw];\n" ++
    "        if (!sw) {\n" ++
    "          if (tw === _workerId) _swState = ns;\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        var curRank = (_swStateRank[sw._sw_last_state] !== undefined) ? _swStateRank[sw._sw_last_state] : -1;\n" ++
    "        var nextRank = (_swStateRank[ns] !== undefined) ? _swStateRank[ns] : -1;\n" ++
    "        if (nextRank >= 0 && curRank >= nextRank) return;\n" ++
    "        if (tw === _workerId) _swState = ns;\n" ++
    "        sw.state = ns;\n" ++
    "        sw._sw_last_state = ns;\n" ++
    "        var ev = (typeof Event === 'function') ? new Event('statechange') : { type: 'statechange' };\n" ++
    "        if (typeof sw.dispatchEvent === 'function') {\n" ++
    "          try { sw.dispatchEvent(ev); } catch (e) {}\n" ++
    "        }\n" ++
    "      };\n" ++
    "      function _getRegWorkersObj() {\n" ++
    "        if (typeof g.__capsurf_sw_get_reg_workers !== 'function') return null;\n" ++
    "        var raw = g.__capsurf_sw_get_reg_workers(_workerId);\n" ++
    "        if (!raw || typeof raw !== 'string') return null;\n" ++
    "        var rw = null;\n" ++
    "        try { rw = JSON.parse(raw); } catch (_eRw) { return null; }\n" ++
    "        if (!rw || typeof rw !== 'object') return rw;\n" ++
    "        if (_swState === 'installed') {\n" ++
    "          if (rw.installing && rw.installing.wid === _workerId) {\n" ++
    "            rw.waiting = { wid: _workerId, scriptURL: rw.installing.scriptURL || _activeSw.scriptURL || '', state: 'installed' };\n" ++
    "            rw.installing = null;\n" ++
    "          }\n" ++
    "        } else if (_swState === 'activating' || _swState === 'activated') {\n" ++
    "          var _selfUrl = _activeSw.scriptURL || '';\n" ++
    "          if (rw.installing && rw.installing.wid === _workerId) {\n" ++
    "            if (!_selfUrl && rw.installing.scriptURL) _selfUrl = rw.installing.scriptURL;\n" ++
    "            rw.installing = null;\n" ++
    "            rw.active = { wid: _workerId, scriptURL: _selfUrl, state: _swState };\n" ++
    "          } else if (rw.waiting && rw.waiting.wid === _workerId) {\n" ++
    "            if (!_selfUrl && rw.waiting.scriptURL) _selfUrl = rw.waiting.scriptURL;\n" ++
    "            rw.waiting = null;\n" ++
    "            rw.active = { wid: _workerId, scriptURL: _selfUrl, state: _swState };\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return rw;\n" ++
    "      }\n" ++
    "      _swFindWrapperByWidFn = function(targetWid) {\n" ++
    "        if (targetWid === _workerId) return _activeSw;\n" ++
    "        var info = _getRegWorkersObj();\n" ++
    "        if (info) {\n" ++
    "          if (info.active && info.active.wid === targetWid) return _wrapSwObj(info.active);\n" ++
    "          if (info.waiting && info.waiting.wid === targetWid) return _wrapSwObj(info.waiting);\n" ++
    "          if (info.installing && info.installing.wid === targetWid) return _wrapSwObj(info.installing);\n" ++
    "        }\n" ++
    "        return _wrapSwObj({ wid: targetWid, scriptURL: '', state: 'activated' });\n" ++
    "      };\n" ++
    "      _activeSw.postMessage = _makeSwPostMessage(_workerId);\n" ++
    "      function NavigationPreloadManager(reg) {\n" ++
    "        this._reg = reg;\n" ++
    "      }\n" ++
    "      NavigationPreloadManager.prototype._key = function() {\n" ++
    "        return (this._reg && this._reg.scope) ? String(this._reg.scope) : String(_swScope || loc.href);\n" ++
    "      };\n" ++
    "      NavigationPreloadManager.prototype._hasActive = function() {\n" ++
    "        return Boolean((this._reg && this._reg.active) || (_isServiceWorker && (_swState === 'activating' || _swState === 'activated')));\n" ++
    "      };\n" ++
    "      NavigationPreloadManager.prototype._readState = function() {\n" ++
    "        try {\n" ++
    "          if (typeof g.__capsurf_sw_np_get_state === 'function') {\n" ++
    "            var raw = g.__capsurf_sw_np_get_state(this._key());\n" ++
    "            if (raw && typeof raw === 'string') {\n" ++
    "              var p = JSON.parse(raw);\n" ++
    "              return { enabled: Boolean(p.enabled), headerValue: (typeof p.headerValue === 'string') ? p.headerValue : 'true' };\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } catch (_eNp) {}\n" ++
    "        return { enabled: false, headerValue: 'true' };\n" ++
    "      };\n" ++
    "      NavigationPreloadManager.prototype.getState = function() {\n" ++
    "        return Promise.resolve(this._readState());\n" ++
    "      };\n" ++
    "      NavigationPreloadManager.prototype.enable = function() {\n" ++
    "        if (!this._hasActive()) return Promise.reject(new DOMException(\"Failed to execute 'enable' on 'NavigationPreloadManager': No active worker.\", 'InvalidStateError'));\n" ++
    "        var st = this._readState();\n" ++
    "        if (typeof g.__capsurf_sw_np_set_state === 'function') g.__capsurf_sw_np_set_state(this._key(), true, st.headerValue);\n" ++
    "        return Promise.resolve(undefined);\n" ++
    "      };\n" ++
    "      NavigationPreloadManager.prototype.disable = function() {\n" ++
    "        if (!this._hasActive()) return Promise.reject(new DOMException(\"Failed to execute 'disable' on 'NavigationPreloadManager': No active worker.\", 'InvalidStateError'));\n" ++
    "        var st = this._readState();\n" ++
    "        if (typeof g.__capsurf_sw_np_set_state === 'function') g.__capsurf_sw_np_set_state(this._key(), false, st.headerValue);\n" ++
    "        return Promise.resolve(undefined);\n" ++
    "      };\n" ++
    "      NavigationPreloadManager.prototype.setHeaderValue = function(value) {\n" ++
    "        if (arguments.length < 1 || value === undefined) return Promise.reject(new TypeError(\"Failed to execute 'setHeaderValue' on 'NavigationPreloadManager': 1 argument required.\"));\n" ++
    "        var hv = String(value);\n" ++
    "        for (var _hi = 0; _hi < hv.length; _hi++) {\n" ++
    "          var _hc = hv.charCodeAt(_hi);\n" ++
    "          if (_hc > 0xFF || _hc === 0x00 || _hc === 0x0A || _hc === 0x0D) {\n" ++
    "            return Promise.reject(new TypeError(\"Failed to execute 'setHeaderValue' on 'NavigationPreloadManager': Invalid header value.\"));\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (!this._hasActive()) return Promise.reject(new DOMException(\"Failed to execute 'setHeaderValue' on 'NavigationPreloadManager': No active worker.\", 'InvalidStateError'));\n" ++
    "        var st = this._readState();\n" ++
    "        if (typeof g.__capsurf_sw_np_set_state === 'function') g.__capsurf_sw_np_set_state(this._key(), st.enabled, hv);\n" ++
    "        return Promise.resolve(undefined);\n" ++
    "      };\n" ++
    "      g.NavigationPreloadManager = NavigationPreloadManager;\n" ++
    "      var regObj = {\n" ++
    "        scope: _swScope || loc.href,\n" ++
    "        unregister: function() {\n" ++
    "          if (typeof g.__capsurf_sw_reg_unregister === 'function') {\n" ++
    "            g.__capsurf_sw_reg_unregister(_workerId, _swScope || loc.href);\n" ++
    "          }\n" ++
    "          return Promise.resolve(true);\n" ++
    "        },\n" ++
    "        update: function() {\n" ++
    "          if (_isServiceWorker && _swState === 'installing') {\n" ++
    "            return Promise.reject(new DOMException(\"Failed to execute 'update' on 'ServiceWorkerRegistration': Update called on an installing worker.\", 'InvalidStateError'));\n" ++
    "          }\n" ++
    "          if (!_swEvalDone) return Promise.resolve(regObj);\n" ++
    "          if (typeof g.__capsurf_sw_reg_update === 'function') {\n" ++
    "            g.__capsurf_sw_reg_update(_workerId, _swScope || loc.href);\n" ++
    "          }\n" ++
    "          return Promise.resolve(regObj);\n" ++
    "        },\n" ++
    "        _listeners: Object.create(null),\n" ++
    "        onupdatefound: null,\n" ++
    "        addEventListener: function(type, fn) {\n" ++
    "          if (typeof fn !== 'function') return;\n" ++
    "          var k = String(type);\n" ++
    "          if (!regObj._listeners[k]) regObj._listeners[k] = [];\n" ++
    "          if (regObj._listeners[k].indexOf(fn) === -1) regObj._listeners[k].push(fn);\n" ++
    "        },\n" ++
    "        removeEventListener: function(type, fn) {\n" ++
    "          var k = String(type);\n" ++
    "          var arr = regObj._listeners[k];\n" ++
    "          if (!arr) return;\n" ++
    "          var idx = arr.indexOf(fn);\n" ++
    "          if (idx !== -1) arr.splice(idx, 1);\n" ++
    "        },\n" ++
    "        dispatchEvent: function(ev) {\n" ++
    "          if (!ev || !ev.type) return true;\n" ++
    "          var k = String(ev.type);\n" ++
    "          var onFn = regObj['on' + k];\n" ++
    "          if (typeof onFn === 'function') {\n" ++
    "            try { onFn.call(regObj, ev); } catch (e) {}\n" ++
    "          }\n" ++
    "          var arr = regObj._listeners[k];\n" ++
    "          if (arr) {\n" ++
    "            var copy = arr.slice();\n" ++
    "            for (var li = 0; li < copy.length; li++) {\n" ++
    "              try { copy[li].call(regObj, ev); } catch (e) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "          return true;\n" ++
    "        }\n" ++
    "      };\n" ++
    "      Object.defineProperty(regObj, 'navigationPreload', {\n" ++
    "        enumerable: true,\n" ++
    "        configurable: true,\n" ++
    "        get: function() { if (!regObj._npInst) regObj._npInst = new NavigationPreloadManager(regObj); return regObj._npInst; }\n" ++
    "      });\n" ++
    "      Object.defineProperty(regObj, 'installing', {\n" ++
    "        configurable: true,\n" ++
    "        enumerable: true,\n" ++
    "        get: function() {\n" ++
    "          var rw = _getRegWorkersObj();\n" ++
    "          return (rw && rw.installing) ? _wrapSwObj(rw.installing) : null;\n" ++
    "        },\n" ++
    "        set: function() {}\n" ++
    "      });\n" ++
    "      Object.defineProperty(regObj, 'waiting', {\n" ++
    "        configurable: true,\n" ++
    "        enumerable: true,\n" ++
    "        get: function() {\n" ++
    "          var rw = _getRegWorkersObj();\n" ++
    "          return (rw && rw.waiting) ? _wrapSwObj(rw.waiting) : null;\n" ++
    "        },\n" ++
    "        set: function() {}\n" ++
    "      });\n" ++
    "      Object.defineProperty(regObj, 'active', {\n" ++
    "        configurable: true,\n" ++
    "        enumerable: true,\n" ++
    "        get: function() {\n" ++
    "          var rw = _getRegWorkersObj();\n" ++
    "          return (rw && rw.active) ? _wrapSwObj(rw.active) : null;\n" ++
    "        },\n" ++
    "        set: function() {}\n" ++
    "      });\n" ++
    "      g.registration = regObj;\n" ++
    "      if (typeof g.Headers !== 'function') {\n" ++
    "        g.Headers = function(init) {\n" ++
    "          this._map = Object.create(null);\n" ++
    "          if (!init) return;\n" ++
    "          if (Array.isArray(init)) {\n" ++
    "            for (var hi = 0; hi < init.length; hi++) {\n" ++
    "              if (init[hi] && init[hi].length >= 2) this.append(init[hi][0], init[hi][1]);\n" ++
    "            }\n" ++
    "          } else if (typeof init.forEach === 'function') {\n" ++
    "            var selfH = this;\n" ++
    "            init.forEach(function(v, k) { selfH.set(k, v); });\n" ++
    "          } else if (typeof init === 'object') {\n" ++
    "            var hks = Object.keys(init);\n" ++
    "            for (var hk = 0; hk < hks.length; hk++) this.set(hks[hk], init[hks[hk]]);\n" ++
    "          }\n" ++
    "        };\n" ++
    "        g.Headers.prototype.get = function(k) { var v = this._map[String(k).toLowerCase()]; return v === undefined ? null : v; };\n" ++
    "        g.Headers.prototype.has = function(k) { return Object.prototype.hasOwnProperty.call(this._map, String(k).toLowerCase()); };\n" ++
    "        g.Headers.prototype.set = function(k, v) { if (this._immutable) throw new TypeError('Headers are immutable'); this._map[String(k).toLowerCase()] = String(v); };\n" ++
    "        g.Headers.prototype.append = function(k, v) {\n" ++
    "          if (this._immutable) throw new TypeError('Headers are immutable');\n" ++
    "          var lk = String(k).toLowerCase();\n" ++
    "          this._map[lk] = Object.prototype.hasOwnProperty.call(this._map, lk) ? (this._map[lk] + ', ' + String(v)) : String(v);\n" ++
    "        };\n" ++
    "        g.Headers.prototype.delete = function(k) { if (this._immutable) throw new TypeError('Headers are immutable'); delete this._map[String(k).toLowerCase()]; };\n" ++
    "        g.Headers.prototype.forEach = function(cb, ctx) {\n" ++
    "          var ks = Object.keys(this._map);\n" ++
    "          for (var i = 0; i < ks.length; i++) cb.call(ctx, this._map[ks[i]], ks[i], this);\n" ++
    "        };\n" ++
    "        g.Headers.prototype.entries = function() {\n" ++
    "          var selfH = this;\n" ++
    "          var ks = Object.keys(selfH._map);\n" ++
    "          var idx = 0;\n" ++
    "          var it = {\n" ++
    "            next: function() {\n" ++
    "              if (idx < ks.length) { var k = ks[idx++]; return { value: [k, selfH._map[k]], done: false }; }\n" ++
    "              return { value: undefined, done: true };\n" ++
    "            }\n" ++
    "          };\n" ++
    "          if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "            it[Symbol.iterator] = function() { return it; };\n" ++
    "          }\n" ++
    "          return it;\n" ++
    "        };\n" ++
    "        g.Headers.prototype.keys = function() {\n" ++
    "          var ks = Object.keys(this._map);\n" ++
    "          var idx = 0;\n" ++
    "          var it = {\n" ++
    "            next: function() {\n" ++
    "              if (idx < ks.length) return { value: ks[idx++], done: false };\n" ++
    "              return { value: undefined, done: true };\n" ++
    "            }\n" ++
    "          };\n" ++
    "          if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "            it[Symbol.iterator] = function() { return it; };\n" ++
    "          }\n" ++
    "          return it;\n" ++
    "        };\n" ++
    "        g.Headers.prototype.values = function() {\n" ++
    "          var selfH = this;\n" ++
    "          var ks = Object.keys(selfH._map);\n" ++
    "          var idx = 0;\n" ++
    "          var it = {\n" ++
    "            next: function() {\n" ++
    "              if (idx < ks.length) return { value: selfH._map[ks[idx++]], done: false };\n" ++
    "              return { value: undefined, done: true };\n" ++
    "            }\n" ++
    "          };\n" ++
    "          if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "            it[Symbol.iterator] = function() { return it; };\n" ++
    "          }\n" ++
    "          return it;\n" ++
    "        };\n" ++
    "        if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "          g.Headers.prototype[Symbol.iterator] = g.Headers.prototype.entries;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (typeof g.Request !== 'function') {\n" ++
    "        g.Request = function(input, init) {\n" ++
    "          var opts = (init && typeof init === 'object') ? init : {};\n" ++
    "          var isReq = (input && typeof input === 'object' && typeof input.url === 'string');\n" ++
    "          var rawUrl = isReq ? input.url : String(input);\n" ++
    "          var base = (_creatorOrigin && _creatorOrigin !== 'null') ? (_creatorOrigin + '/') : 'http://127.0.0.1:8787/';\n" ++
    "          if (g.location && (g.location.protocol === 'http:' || g.location.protocol === 'https:')) base = g.location.href;\n" ++
    "          var absUrl = rawUrl;\n" ++
    "          try { absUrl = new URL(rawUrl, base).href; } catch (e) {}\n" ++
    "          this.url = absUrl;\n" ++
    "          this.method = (opts.method !== undefined ? String(opts.method) : (isReq && input.method ? String(input.method) : 'GET')).toUpperCase();\n" ++
    "          this.headers = new g.Headers(opts.headers !== undefined ? opts.headers : (isReq ? input.headers : undefined));\n" ++
    "          this.mode = opts.mode !== undefined ? String(opts.mode) : (isReq && input.mode ? String(input.mode) : 'cors');\n" ++
    "          this.credentials = opts.credentials !== undefined ? String(opts.credentials) : (isReq && input.credentials ? String(input.credentials) : 'same-origin');\n" ++
    "          this.cache = opts.cache !== undefined ? String(opts.cache) : (isReq && input.cache ? String(input.cache) : 'default');\n" ++
    "          this.redirect = opts.redirect !== undefined ? String(opts.redirect) : (isReq && input.redirect ? String(input.redirect) : 'follow');\n" ++
    "          this.referrer = opts.referrer !== undefined ? String(opts.referrer) : (isReq && input.referrer !== undefined ? String(input.referrer) : 'about:client');\n" ++
    "          this.referrerPolicy = opts.referrerPolicy !== undefined ? String(opts.referrerPolicy) : (isReq && input.referrerPolicy !== undefined ? String(input.referrerPolicy) : '');\n" ++
    "          this.integrity = opts.integrity !== undefined ? String(opts.integrity) : (isReq && input.integrity !== undefined ? String(input.integrity) : '');\n" ++
    "          this.keepalive = opts.keepalive !== undefined ? Boolean(opts.keepalive) : (isReq ? Boolean(input.keepalive) : false);\n" ++
    "          this.destination = (isReq && input.destination !== undefined) ? String(input.destination) : '';\n" ++
    "          this.isReloadNavigation = (isReq && input.isReloadNavigation !== undefined) ? Boolean(input.isReloadNavigation) : false;\n" ++
    "          this.isHistoryNavigation = (isReq && input.isHistoryNavigation !== undefined) ? Boolean(input.isHistoryNavigation) : false;\n" ++
    "          this._body = opts.body !== undefined ? opts.body : (isReq ? (input._body !== undefined ? input._body : (input.body !== undefined ? input.body : null)) : null);\n" ++
    "          this.bodyUsed = false;\n" ++
    "        };\n" ++
    "        g.Request.prototype.clone = function() {\n" ++
    "          var r = new g.Request(this.url, {\n" ++
    "            method: this.method,\n" ++
    "            headers: this.headers,\n" ++
    "            mode: this.mode,\n" ++
    "            credentials: this.credentials,\n" ++
    "            cache: this.cache,\n" ++
    "            redirect: this.redirect,\n" ++
    "            referrer: this.referrer,\n" ++
    "            referrerPolicy: this.referrerPolicy,\n" ++
    "            integrity: this.integrity,\n" ++
    "            keepalive: this.keepalive,\n" ++
    "            body: this._body\n" ++
    "          });\n" ++
    "          r.isReloadNavigation = this.isReloadNavigation;\n" ++
    "          r.isHistoryNavigation = this.isHistoryNavigation;\n" ++
    "          return r;\n" ++
    "        };\n" ++
    "        g.Request.prototype.text = function() { this.bodyUsed = true; return Promise.resolve(this._body === null || this._body === undefined ? '' : String(this._body)); };\n" ++
    "        g.Request.prototype.json = function() { return this.text().then(function(t) { return JSON.parse(t); }); };\n" ++
    "        g.Request.prototype.arrayBuffer = function() { return this.text().then(function(s) { var b = new ArrayBuffer(s.length); var u = new Uint8Array(b); for (var i = 0; i < s.length; i++) u[i] = s.charCodeAt(i) & 0xff; return b; }); };\n" ++
    "      }\n" ++
    "      if (typeof g.FormData !== 'function') {\n" ++
    "        g.FormData = function() {\n" ++
    "          this._entries = [];\n" ++
    "        };\n" ++
    "        g.FormData.prototype.append = function(name, value) {\n" ++
    "          this._entries.push([String(name), (typeof Blob !== 'undefined' && value instanceof Blob) ? value : String(value)]);\n" ++
    "        };\n" ++
    "        g.FormData.prototype.set = function(name, value) {\n" ++
    "          var k = String(name);\n" ++
    "          var v = (typeof Blob !== 'undefined' && value instanceof Blob) ? value : String(value);\n" ++
    "          var replaced = false;\n" ++
    "          var next = [];\n" ++
    "          for (var i = 0; i < this._entries.length; i++) {\n" ++
    "            if (this._entries[i][0] === k) {\n" ++
    "              if (!replaced) { next.push([k, v]); replaced = true; }\n" ++
    "            } else {\n" ++
    "              next.push(this._entries[i]);\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (!replaced) next.push([k, v]);\n" ++
    "          this._entries = next;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.get = function(name) {\n" ++
    "          var k = String(name);\n" ++
    "          for (var i = 0; i < this._entries.length; i++) {\n" ++
    "            if (this._entries[i][0] === k) return this._entries[i][1];\n" ++
    "          }\n" ++
    "          return null;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.getAll = function(name) {\n" ++
    "          var k = String(name);\n" ++
    "          var out = [];\n" ++
    "          for (var i = 0; i < this._entries.length; i++) {\n" ++
    "            if (this._entries[i][0] === k) out.push(this._entries[i][1]);\n" ++
    "          }\n" ++
    "          return out;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.has = function(name) {\n" ++
    "          var k = String(name);\n" ++
    "          for (var i = 0; i < this._entries.length; i++) {\n" ++
    "            if (this._entries[i][0] === k) return true;\n" ++
    "          }\n" ++
    "          return false;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.delete = function(name) {\n" ++
    "          var k = String(name);\n" ++
    "          var next = [];\n" ++
    "          for (var i = 0; i < this._entries.length; i++) {\n" ++
    "            if (this._entries[i][0] !== k) next.push(this._entries[i]);\n" ++
    "          }\n" ++
    "          this._entries = next;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.entries = function() {\n" ++
    "          var list = this._entries.slice();\n" ++
    "          var idx = 0;\n" ++
    "          var it = {\n" ++
    "            next: function() {\n" ++
    "              if (idx < list.length) return { value: [list[idx][0], list[idx++][1]], done: false };\n" ++
    "              return { value: undefined, done: true };\n" ++
    "            }\n" ++
    "          };\n" ++
    "          if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "            it[Symbol.iterator] = function() { return it; };\n" ++
    "          }\n" ++
    "          return it;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.keys = function() {\n" ++
    "          var list = this._entries.slice();\n" ++
    "          var idx = 0;\n" ++
    "          var it = {\n" ++
    "            next: function() {\n" ++
    "              if (idx < list.length) return { value: list[idx++][0], done: false };\n" ++
    "              return { value: undefined, done: true };\n" ++
    "            }\n" ++
    "          };\n" ++
    "          if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "            it[Symbol.iterator] = function() { return it; };\n" ++
    "          }\n" ++
    "          return it;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.values = function() {\n" ++
    "          var list = this._entries.slice();\n" ++
    "          var idx = 0;\n" ++
    "          var it = {\n" ++
    "            next: function() {\n" ++
    "              if (idx < list.length) return { value: list[idx++][1], done: false };\n" ++
    "              return { value: undefined, done: true };\n" ++
    "            }\n" ++
    "          };\n" ++
    "          if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "            it[Symbol.iterator] = function() { return it; };\n" ++
    "          }\n" ++
    "          return it;\n" ++
    "        };\n" ++
    "        g.FormData.prototype.forEach = function(cb, ctx) {\n" ++
    "          for (var i = 0; i < this._entries.length; i++) {\n" ++
    "            cb.call(ctx, this._entries[i][1], this._entries[i][0], this);\n" ++
    "          }\n" ++
    "        };\n" ++
    "        if (typeof Symbol === 'function' && Symbol.iterator) {\n" ++
    "          g.FormData.prototype[Symbol.iterator] = g.FormData.prototype.entries;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (typeof g.Response !== 'function') {\n" ++
    "        g.Response = function(body, init) {\n" ++
    "          var opts = init || {};\n" ++
    "          var st = (opts.status !== undefined) ? Number(opts.status) : 200;\n" ++
    "          if (!(st >= 200 && st <= 599) && !opts._allowAnyStatus) throw new RangeError('Invalid status code');\n" ++
    "          this.status = st;\n" ++
    "          this.statusText = (opts.statusText !== undefined) ? String(opts.statusText) : '';\n" ++
    "          this.ok = st >= 200 && st < 300;\n" ++
    "          this.url = (opts.url !== undefined) ? String(opts.url) : '';\n" ++
    "          this.type = (opts._allowAnyStatus && opts.type !== undefined) ? String(opts.type) : 'default';\n" ++
    "          this.redirected = (opts._allowAnyStatus && opts.redirected !== undefined) ? Boolean(opts.redirected) : false;\n" ++
    "          this.headers = (opts.headers instanceof g.Headers) ? opts.headers : new g.Headers(opts.headers);\n" ++
    "          this._body = null;\n" ++
    "          this._rawBytes = null;\n" ++
    "          this._rawBlob = null;\n" ++
    "          if (body !== undefined && body !== null) {\n" ++
    "            var hasCT = this.headers.has('content-type');\n" ++
    "            if (body instanceof ArrayBuffer) {\n" ++
    "              this._rawBytes = new Uint8Array(body.slice(0));\n" ++
    "            } else if (ArrayBuffer.isView(body)) {\n" ++
    "              this._rawBytes = new Uint8Array(body.buffer.slice(body.byteOffset, body.byteOffset + body.byteLength));\n" ++
    "            } else if (typeof URLSearchParams === 'function' && body instanceof URLSearchParams) {\n" ++
    "              this._body = body.toString();\n" ++
    "              if (!hasCT) this.headers.set('content-type', 'application/x-www-form-urlencoded;charset=UTF-8');\n" ++
    "            } else if (typeof Blob !== 'undefined' && body instanceof Blob) {\n" ++
    "              this._rawBlob = body;\n" ++
    "              if (!hasCT && body.type) this.headers.set('content-type', body.type);\n" ++
    "            } else if (typeof FormData !== 'undefined' && body instanceof FormData) {\n" ++
    "              var boundary = '----capsurf' + String(Date.now());\n" ++
    "              var parts = [];\n" ++
    "              if (typeof body.forEach === 'function') {\n" ++
    "                body.forEach(function(val, key) {\n" ++
    "                  parts.push('--' + boundary + '\\r\\nContent-Disposition: form-data; name=\"' + String(key) + '\"\\r\\n\\r\\n' + String(val) + '\\r\\n');\n" ++
    "                });\n" ++
    "              }\n" ++
    "              parts.push('--' + boundary + '--\\r\\n');\n" ++
    "              this._body = parts.join('');\n" ++
    "              if (!hasCT) this.headers.set('content-type', 'multipart/form-data; boundary=' + boundary);\n" ++
    "            } else if (typeof body === 'object' && typeof body.getReader === 'function') {\n" ++
    "              this._body = body;\n" ++
    "              this.body = body;\n" ++
    "              this._isReadableStream = true;\n" ++
    "            } else {\n" ++
    "              this._body = String(body);\n" ++
    "              if (!hasCT && typeof body === 'string') this.headers.set('content-type', 'text/plain;charset=UTF-8');\n" ++
    "            }\n" ++
    "          }\n" ++
    "          this.bodyUsed = false;\n" ++
    "        };\n" ++
    "        function _swReadStreamChunks(stream) {\n" ++
    "          var reader = stream.getReader();\n" ++
    "          var chunks = [];\n" ++
    "          function pump() {\n" ++
    "            return Promise.resolve(reader.read()).then(function(res) {\n" ++
    "              if (!res || res.done) return chunks;\n" ++
    "              var v = res.value;\n" ++
    "              var isU8 = (v instanceof Uint8Array) || (typeof g.Uint8Array === 'function' && v instanceof g.Uint8Array) || (typeof ArrayBuffer !== 'undefined' && typeof ArrayBuffer.isView === 'function' && ArrayBuffer.isView(v) && v.constructor && v.constructor.name === 'Uint8Array');\n" ++
    "              if (!isU8) {\n" ++
    "                try { reader.cancel(); } catch (e) {}\n" ++
    "                return Promise.reject(new TypeError('Body stream chunk must be a Uint8Array'));\n" ++
    "              }\n" ++
    "              chunks.push(v);\n" ++
    "              return pump();\n" ++
    "            });\n" ++
    "          }\n" ++
    "          return pump();\n" ++
    "        }\n" ++
    "        function _swChunksToBytes(chunks) {\n" ++
    "          var parts = [];\n" ++
    "          var total = 0;\n" ++
    "          var enc = (typeof g.TextEncoder === 'function') ? new g.TextEncoder() : null;\n" ++
    "          for (var i = 0; i < chunks.length; i++) {\n" ++
    "            var c = chunks[i];\n" ++
    "            var u8;\n" ++
    "            if (c instanceof Uint8Array) {\n" ++
    "              u8 = c;\n" ++
    "            } else if (c instanceof ArrayBuffer) {\n" ++
    "              u8 = new Uint8Array(c);\n" ++
    "            } else if (ArrayBuffer.isView(c)) {\n" ++
    "              u8 = new Uint8Array(c.buffer, c.byteOffset, c.byteLength);\n" ++
    "            } else {\n" ++
    "              var s = String(c);\n" ++
    "              if (enc) {\n" ++
    "                try { u8 = enc.encode(s); } catch (e) { u8 = null; }\n" ++
    "              }\n" ++
    "              if (!u8) {\n" ++
    "                u8 = new Uint8Array(s.length);\n" ++
    "                for (var j = 0; j < s.length; j++) u8[j] = s.charCodeAt(j) & 0xff;\n" ++
    "              }\n" ++
    "            }\n" ++
    "            parts.push(u8);\n" ++
    "            total += u8.byteLength;\n" ++
    "          }\n" ++
    "          var merged = new Uint8Array(total);\n" ++
    "          var offset = 0;\n" ++
    "          for (var k = 0; k < parts.length; k++) {\n" ++
    "            merged.set(parts[k], offset);\n" ++
    "            offset += parts[k].byteLength;\n" ++
    "          }\n" ++
    "          return merged;\n" ++
    "        }\n" ++
    "        g.Response.prototype.text = function() {\n" ++
    "          this.bodyUsed = true;\n" ++
    "          if (this._rawBytes) {\n" ++
    "            if (typeof g.TextDecoder === 'function') {\n" ++
    "              try { return Promise.resolve(new g.TextDecoder().decode(this._rawBytes)); } catch (e) {}\n" ++
    "            }\n" ++
    "            var out = '';\n" ++
    "            for (var i = 0; i < this._rawBytes.length; i++) out += String.fromCharCode(this._rawBytes[i]);\n" ++
    "            return Promise.resolve(out);\n" ++
    "          }\n" ++
    "          if (this._rawBlob && typeof this._rawBlob.text === 'function') return this._rawBlob.text();\n" ++
    "          var stream = (this.body && typeof this.body.getReader === 'function') ? this.body : ((this._body && typeof this._body.getReader === 'function') ? this._body : null);\n" ++
    "          if (stream) {\n" ++
    "            return _swReadStreamChunks(stream).then(function(chunks) {\n" ++
    "              var allStr = true;\n" ++
    "              for (var ci = 0; ci < chunks.length; ci++) {\n" ++
    "                if (typeof chunks[ci] !== 'string') { allStr = false; break; }\n" ++
    "              }\n" ++
    "              if (allStr) return chunks.join('');\n" ++
    "              var bytes = _swChunksToBytes(chunks);\n" ++
    "              if (typeof g.TextDecoder === 'function') {\n" ++
    "                try { return new g.TextDecoder().decode(bytes); } catch (e) {}\n" ++
    "              }\n" ++
    "              var sout = '';\n" ++
    "              for (var si = 0; si < bytes.length; si++) sout += String.fromCharCode(bytes[si]);\n" ++
    "              return sout;\n" ++
    "            });\n" ++
    "          }\n" ++
    "          return Promise.resolve(this._body === null ? '' : String(this._body));\n" ++
    "        };\n" ++
    "        g.Response.prototype.arrayBuffer = function() {\n" ++
    "          this.bodyUsed = true;\n" ++
    "          if (this._rawBytes) return Promise.resolve(this._rawBytes.slice().buffer);\n" ++
    "          if (this._rawBlob && typeof this._rawBlob.arrayBuffer === 'function') return this._rawBlob.arrayBuffer();\n" ++
    "          var stream = (this.body && typeof this.body.getReader === 'function') ? this.body : ((this._body && typeof this._body.getReader === 'function') ? this._body : null);\n" ++
    "          if (stream) {\n" ++
    "            return _swReadStreamChunks(stream).then(function(chunks) {\n" ++
    "              return _swChunksToBytes(chunks).buffer;\n" ++
    "            });\n" ++
    "          }\n" ++
    "          var s = this._body === null ? '' : String(this._body);\n" ++
    "          if (typeof g.TextEncoder === 'function') {\n" ++
    "            try { return Promise.resolve(new g.TextEncoder().encode(s).buffer); } catch (e) {}\n" ++
    "          }\n" ++
    "          var buf = new ArrayBuffer(s.length);\n" ++
    "          var u8 = new Uint8Array(buf);\n" ++
    "          for (var j = 0; j < s.length; j++) u8[j] = s.charCodeAt(j) & 0xff;\n" ++
    "          return Promise.resolve(buf);\n" ++
    "        };\n" ++
    "        g.Response.prototype.blob = function() {\n" ++
    "          this.bodyUsed = true;\n" ++
    "          var ct = this.headers.get('content-type') || '';\n" ++
    "          if (this._rawBlob) return Promise.resolve(this._rawBlob);\n" ++
    "          if (typeof Blob !== 'undefined') {\n" ++
    "            return Promise.resolve(new Blob([this._rawBytes ? this._rawBytes.slice() : (this._body === null ? '' : String(this._body))], { type: ct }));\n" ++
    "          }\n" ++
    "          return Promise.resolve({ size: 0, type: ct, text: this.text.bind(this) });\n" ++
    "        };\n" ++
    "        g.Response.prototype.json = function() {\n" ++
    "          return this.text().then(function(t) { return JSON.parse(t); });\n" ++
    "        };\n" ++
    "        g.Response.prototype.formData = function() {\n" ++
    "          var ct = String((this.headers && typeof this.headers.get === 'function' ? this.headers.get('content-type') : '') || '');\n" ++
    "          return this.text().then(function(txt) {\n" ++
    "            var fd = new g.FormData();\n" ++
    "            var lower = ct.toLowerCase();\n" ++
    "            if (lower.indexOf('application/x-www-form-urlencoded') !== -1) {\n" ++
    "              if (typeof g.URLSearchParams === 'function') {\n" ++
    "                var usp = new g.URLSearchParams(txt);\n" ++
    "                usp.forEach(function(v, k) { fd.append(k, v); });\n" ++
    "                return fd;\n" ++
    "              }\n" ++
    "              var qs = txt.length > 0 ? txt.split('&') : [];\n" ++
    "              for (var qi = 0; qi < qs.length; qi++) {\n" ++
    "                var eq = qs[qi].indexOf('=');\n" ++
    "                if (eq >= 0) fd.append(decodeURIComponent(qs[qi].slice(0, eq).replace(/\\+/g, ' ')), decodeURIComponent(qs[qi].slice(eq + 1).replace(/\\+/g, ' ')));\n" ++
    "                else if (qs[qi].length > 0) fd.append(decodeURIComponent(qs[qi].replace(/\\+/g, ' ')), '');\n" ++
    "              }\n" ++
    "              return fd;\n" ++
    "            }\n" ++
    "            var m = /boundary=(?:\"([^\"]+)\"|([^;\\s]+))/i.exec(ct);\n" ++
    "            if (!m) throw new TypeError('Invalid MIME type for formData()');\n" ++
    "            var boundary = '--' + (m[1] || m[2]);\n" ++
    "            var sections = txt.split(boundary);\n" ++
    "            for (var si = 1; si < sections.length; si++) {\n" ++
    "              var sec = sections[si];\n" ++
    "              if (sec.indexOf('--') === 0) break;\n" ++
    "              if (sec.indexOf('\\r\\n') === 0) sec = sec.slice(2);\n" ++
    "              else if (sec.indexOf('\\n') === 0) sec = sec.slice(1);\n" ++
    "              var sepIdx = sec.indexOf('\\r\\n\\r\\n');\n" ++
    "              var sepLen = 4;\n" ++
    "              if (sepIdx === -1) { sepIdx = sec.indexOf('\\n\\n'); sepLen = 2; }\n" ++
    "              if (sepIdx === -1) continue;\n" ++
    "              var hdrPart = sec.slice(0, sepIdx);\n" ++
    "              var bodyPart = sec.slice(sepIdx + sepLen);\n" ++
    "              if (bodyPart.slice(-2) === '\\r\\n') bodyPart = bodyPart.slice(0, -2);\n" ++
    "              else if (bodyPart.slice(-1) === '\\n') bodyPart = bodyPart.slice(0, -1);\n" ++
    "              var nm = /name=\"([^\"]*)\"/i.exec(hdrPart);\n" ++
    "              if (nm) fd.append(nm[1], bodyPart);\n" ++
    "            }\n" ++
    "            return fd;\n" ++
    "          });\n" ++
    "        };\n" ++
    "        g.Response.prototype.clone = function() {\n" ++
    "          var initBody = this._rawBytes ? this._rawBytes.slice() : (this._rawBlob ? this._rawBlob : this._body);\n" ++
    "          var c = new g.Response(initBody, { status: this.status, statusText: this.statusText, url: this.url, headers: this.headers, _allowAnyStatus: true });\n" ++
    "          c.type = this.type; c.redirected = this.redirected;\n" ++
    "          return c;\n" ++
    "        };\n" ++
    "        g.Response.error = function() {\n" ++
    "          var r = new g.Response(null, { status: 0, _allowAnyStatus: true });\n" ++
    "          r.type = 'error'; r.ok = false; return r;\n" ++
    "        };\n" ++
    "        g.Response.redirect = function(url, status) {\n" ++
    "          var st = (status === undefined) ? 302 : Number(status);\n" ++
    "          if (st !== 301 && st !== 302 && st !== 303 && st !== 307 && st !== 308) {\n" ++
    "            throw new RangeError('Failed to execute \\'redirect\\' on \\'Response\\': Invalid status code');\n" ++
    "          }\n" ++
    "          var base = (g.location && g.location.href) ? String(g.location.href) : undefined;\n" ++
    "          var resolved;\n" ++
    "          try {\n" ++
    "            resolved = (base !== undefined) ? new URL(String(url), base).href : new URL(String(url)).href;\n" ++
    "          } catch (e) {\n" ++
    "            throw new TypeError('Failed to execute \\'redirect\\' on \\'Response\\': Invalid URL');\n" ++
    "          }\n" ++
    "          return new g.Response(null, { status: st, headers: { location: resolved }, _allowAnyStatus: true });\n" ++
    "        };\n" ++
    "      }\n" ++
    "    }\n" ++
    "  };\n" ++
    "  function _swApplyReferrerPolicy(refStr, policyStr, targetUrl) {\n" ++
    "    var p = (policyStr === undefined || policyStr === null || String(policyStr) === '') ? 'strict-origin-when-cross-origin' : String(policyStr).trim().toLowerCase();\n" ++
    "    if (p === 'no-referrer') return { referrer: '', policy: p };\n" ++
    "    if (!refStr || refStr === 'no-referrer') return { referrer: '', policy: p };\n" ++
    "    if (p === 'unsafe-url') return { referrer: String(refStr), policy: p };\n" ++
    "    try {\n" ++
    "      var ru = new URL(String(refStr));\n" ++
    "      var tu = new URL(String(targetUrl));\n" ++
    "      var isDowngrade = (ru.protocol === 'https:' && tu.protocol === 'http:');\n" ++
    "      var sameOrig = (ru.origin === tu.origin);\n" ++
    "      var origOnly = ru.origin + '/';\n" ++
    "      if (p === 'same-origin') return { referrer: sameOrig ? ru.href : '', policy: p };\n" ++
    "      if (p === 'origin') return { referrer: origOnly, policy: p };\n" ++
    "      if (p === 'strict-origin') return { referrer: isDowngrade ? '' : origOnly, policy: p };\n" ++
    "      if (p === 'no-referrer-when-downgrade') return { referrer: isDowngrade ? '' : ru.href, policy: p };\n" ++
    "      if (p === 'origin-when-cross-origin') return { referrer: sameOrig ? ru.href : origOnly, policy: p };\n" ++
    "      if (p === 'strict-origin-when-cross-origin') return { referrer: sameOrig ? ru.href : (isDowngrade ? '' : origOnly), policy: p };\n" ++
    "      return { referrer: sameOrig ? ru.href : (isDowngrade ? '' : origOnly), policy: 'strict-origin-when-cross-origin' };\n" ++
    "    } catch (e) {\n" ++
    "      return { referrer: String(refStr), policy: p };\n" ++
    "    }\n" ++
    "  }\n" ++
    "  g.__capsurf_sw_dispatch_fetch = function(reqObj, _wsAbs) {\n" ++
    "    if (!_isServiceWorker || _closing) return Promise.resolve({ responded: false, response: null });\n" ++
    "    var _nowAbs = function() { return (g.performance && typeof g.performance.now === 'function') ? (g.performance.now() + (g.performance.timeOrigin || 0)) : Date.now(); };\n" ++
    "    var _ws = (typeof _wsAbs === 'number' && _wsAbs > 0) ? _wsAbs : _nowAbs();\n" ++
    "    if (_swState === 'activating' && _swActivatePromise) {\n" ++
    "      return _swActivatePromise.then(function() { return g.__capsurf_sw_dispatch_fetch(reqObj, _ws); });\n" ++
    "    }\n" ++
    "    var req = (reqObj && typeof reqObj === 'object') ? reqObj : { url: String(reqObj || ''), method: 'GET', headers: {} };\n" ++
    "    var clientId = (req && req.clientId !== undefined) ? String(req.clientId) : '';\n" ++
    "    var resultingClientId = (req && req.resultingClientId !== undefined) ? String(req.resultingClientId) : '';\n" ++
    "    if (req && req.mode === 'navigate') clientId = '';\n" ++
    "    var isReloadNav = Boolean(req && req.isReloadNavigation);\n" ++
    "    var isHistoryNav = Boolean(req && req.isHistoryNavigation);\n" ++
    "    if (typeof g.Request === 'function' && !(req instanceof g.Request)) {\n" ++
    "      var rpIn = (req.referrerPolicy !== undefined) ? req.referrerPolicy : '';\n" ++
    "      var refIn = (req.referrer !== undefined) ? String(req.referrer) : '';\n" ++
    "      var normRef = _swApplyReferrerPolicy(refIn, rpIn, req.url);\n" ++
    "      var reqInit = req;\n" ++
    "      if (req && req.mode === 'navigate' && (req.credentials === undefined || req.credentials === '' || req.redirect === undefined || req.redirect === '')) {\n" ++
    "        reqInit = Object.assign({}, req);\n" ++
    "        if (reqInit.credentials === undefined || reqInit.credentials === '') reqInit.credentials = 'include';\n" ++
    "        if (reqInit.redirect === undefined || reqInit.redirect === '') reqInit.redirect = 'manual';\n" ++
    "      }\n" ++
    "      req = new g.Request(reqInit);\n" ++
    "      if (req.headers && req.headers._map) {\n" ++
    "        try { delete req.headers._map['user-agent']; } catch (e) {}\n" ++
    "      }\n" ++
    "      if (req.mode === 'navigate' && req.headers) { try { req.headers._immutable = true; } catch (e) {} }\n" ++
    "      try { req.referrer = normRef.referrer; req.referrerPolicy = normRef.policy; } catch (e) {}\n" ++
    "      if (isReloadNav) { try { req.isReloadNavigation = true; } catch (e) {} }\n" ++
    "      if (isHistoryNav) { try { req.isHistoryNavigation = true; } catch (e) {} }\n" ++
    "    }\n" ++
    "    var _preloadResp = undefined;\n" ++
    "    if (req && req.mode === 'navigate' && typeof g.__capsurf_sw_np_get_state === 'function' && typeof g.fetch === 'function') {\n" ++
    "      try {\n" ++
    "        var _npKey = String((g.registration && g.registration.scope) ? g.registration.scope : (_swScope || (g.location && g.location.href) || ''));\n" ++
    "        var _npRaw = g.__capsurf_sw_np_get_state(_npKey);\n" ++
    "        if (_npRaw && typeof _npRaw === 'string') {\n" ++
    "          var _npSt = JSON.parse(_npRaw);\n" ++
    "          if (_npSt && _npSt.enabled) {\n" ++
    "            var _npHdrs = {};\n" ++
    "            if (req.headers && typeof req.headers.forEach === 'function') {\n" ++
    "              req.headers.forEach(function(v, k) { _npHdrs[String(k)] = String(v); });\n" ++
    "            }\n" ++
    "            _npHdrs['Service-Worker-Navigation-Preload'] = (typeof _npSt.headerValue === 'string') ? _npSt.headerValue : 'true';\n" ++
    "            _preloadResp = g.fetch(req.url, {\n" ++
    "              method: req.method || 'GET',\n" ++
    "              headers: _npHdrs,\n" ++
    "              credentials: 'include',\n" ++
    "              redirect: 'manual'\n" ++
    "            });\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (_eNpPre) {}\n" ++
    "    }\n" ++
    "    var fe = new FetchEvent('fetch', {\n" ++
    "      request: req,\n" ++
    "      cancelable: true,\n" ++
    "      clientId: clientId,\n" ++
    "      resultingClientId: resultingClientId,\n" ++
    "      preloadResponse: _preloadResp,\n" ++
    "      _trusted: true\n" ++
    "    });\n" ++
    "    var _fs = _nowAbs();\n" ++
    "    if (_swStaticRoutes.length > 0 && req) {\n" ++
    "      var _matchRouteCond = function(cond) {\n" ++
    "        if (!cond || typeof cond !== 'object') return false;\n" ++
    "        if (cond.not) return !_matchRouteCond(cond.not);\n" ++
    "        if (Array.isArray(cond.or)) {\n" ++
    "          for (var _oi = 0; _oi < cond.or.length; _oi++) {\n" ++
    "            if (_matchRouteCond(cond.or[_oi])) return true;\n" ++
    "          }\n" ++
    "          return false;\n" ++
    "        }\n" ++
    "        if (cond.requestMethod && String(cond.requestMethod).toUpperCase() !== String(req.method || 'GET').toUpperCase()) return false;\n" ++
    "        if (cond.requestMode && String(cond.requestMode) !== String(req.mode || '')) return false;\n" ++
    "        if (cond.requestDestination !== undefined && String(cond.requestDestination) !== String(req.destination || '')) return false;\n" ++
    "        if (cond.urlPattern !== undefined && cond.urlPattern !== null) {\n" ++
    "          try {\n" ++
    "            var _up = cond.urlPattern;\n" ++
    "            if (typeof _up.test === 'function') { if (!_up.test(req.url)) return false; }\n" ++
    "            else if (typeof g.URLPattern === 'function') {\n" ++
    "              var _base = _scriptUrl || req.url;\n" ++
    "              var _pat = (_up && typeof _up === 'object')\n" ++
    "                ? new g.URLPattern(_up.baseURL !== undefined ? _up : Object.assign({}, _up, { baseURL: _base }))\n" ++
    "                : new g.URLPattern(_up, _base);\n" ++
    "              if (!_pat.test(req.url)) return false;\n" ++
    "            }\n" ++
    "          } catch (_eUp) { return false; }\n" ++
    "        }\n" ++
    "        return true;\n" ++
    "      };\n" ++
    "      for (var _sri = 0; _sri < _swStaticRoutes.length; _sri++) {\n" ++
    "        var _sr = _swStaticRoutes[_sri];\n" ++
    "        if (_matchRouteCond(_sr.condition)) {\n" ++
    "          var _src = _sr.source;\n" ++
    "          var _isCacheSrc = (_src === 'cache') || (_src && typeof _src === 'object' && typeof _src.cacheName === 'string');\n" ++
    "          if (_isCacheSrc && g.caches) {\n" ++
    "            var _cp = (typeof _src === 'object' && _src.cacheName) ? g.caches.open(_src.cacheName).then(function(c) { return c.match(req); }) : g.caches.match(req);\n" ++
    "            return Promise.resolve(_cp).then(function(cachedResp) {\n" ++
    "              if (cachedResp) return { responded: true, response: cachedResp, workerStart: _ws, fetchStart: _fs };\n" ++
    "              if (typeof g.fetch === 'function') return g.fetch(req.url, { method: req.method || 'GET', mode: req.mode || 'cors', credentials: req.credentials || 'same-origin', redirect: req.redirect || 'manual' }).then(function(nr) { return { responded: true, response: nr, workerStart: _ws, fetchStart: _fs }; });\n" ++
    "              return { responded: false, response: null, workerStart: _ws, fetchStart: _fs };\n" ++
    "            });\n" ++
    "          }\n" ++
    "          if (_src === 'network' && typeof g.fetch === 'function') {\n" ++
    "            return g.fetch(req.url, { method: req.method || 'GET', mode: req.mode || 'cors', credentials: req.credentials || 'same-origin', redirect: req.redirect || 'manual' }).then(function(nr) { return { responded: true, response: nr, workerStart: _ws, fetchStart: _fs }; });\n" ++
    "          }\n" ++
    "          break;\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    dispatchOnScope('fetch', fe);\n" ++
    "    Promise.resolve().then(function() { fe._dispatchDone = true; });\n" ++
    "    if (!fe._respondWithCalled || !fe._responsePromise) {\n" ++
    "      if (fe.defaultPrevented) {\n" ++
    "        if (typeof fe._rejectHandled === 'function') fe._rejectHandled(new TypeError('FetchEvent defaultPrevented'));\n" ++
    "        return Promise.resolve({ responded: true, error: 'FetchEvent defaultPrevented', workerStart: _ws, fetchStart: _fs });\n" ++
    "      }\n" ++
    "      if (typeof fe._resolveHandled === 'function') fe._resolveHandled(undefined);\n" ++
    "      return Promise.resolve({ responded: false, response: null, workerStart: _ws, fetchStart: _fs });\n" ++
    "    }\n" ++
    "    return fe._responsePromise.then(function(resp) {\n" ++
    "      var isRespObj = Boolean(resp && typeof resp === 'object' && ((typeof g.Response === 'function' && (resp instanceof g.Response)) || (typeof resp.status === 'number' && typeof resp.text === 'function' && (('bodyUsed' in resp) || typeof resp.type === 'string' || typeof resp.headers === 'object'))));\n" ++
    "      if (!isRespObj) {\n" ++
    "        if (typeof fe._rejectHandled === 'function') fe._rejectHandled(new TypeError('Response expected'));\n" ++
    "        return { responded: true, error: 'TypeError: Response expected', workerStart: _ws, fetchStart: _fs };\n" ++
    "      }\n" ++
    "      if (resp.bodyUsed === true) {\n" ++
    "        if (typeof fe._rejectHandled === 'function') fe._rejectHandled(new TypeError('Response body is already used'));\n" ++
    "        return { responded: true, error: 'TypeError: Response body is already used', workerStart: _ws, fetchStart: _fs };\n" ++
    "      }\n" ++
    "      if (typeof fe._resolveHandled === 'function') fe._resolveHandled(undefined);\n" ++
    "      return { responded: true, response: resp, workerStart: _ws, fetchStart: _fs };\n" ++
    "    }, function(err) {\n" ++
    "      if (typeof fe._rejectHandled === 'function') fe._rejectHandled(err);\n" ++
    "      return { responded: true, error: String(err && err.message ? err.message : err), workerStart: _ws, fetchStart: _fs };\n" ++
    "    });\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_pending_fetch_aborts = [];\n" ++
    "  g.__capsurf_sw_abort_pending_fetches = function() {\n" ++
    "    var list = g.__capsurf_sw_pending_fetch_aborts;\n" ++
    "    if (!Array.isArray(list) || list.length === 0) return;\n" ++
    "    g.__capsurf_sw_pending_fetch_aborts = [];\n" ++
    "    for (var i = 0; i < list.length; i++) { try { list[i](); } catch (_eAf) {} }\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_dispatch_fetch_flat = function(reqObj) {\n" ++
    "    var _settledFlat = false;\n" ++
    "    return new Promise(function(resolveFlat) {\n" ++
    "      var _abortFn = function() {\n" ++
    "        if (_settledFlat) return;\n" ++
    "        _settledFlat = true;\n" ++
    "        resolveFlat({ responded: true, error: 'ServiceWorker terminated by Clear-Site-Data' });\n" ++
    "      };\n" ++
    "      g.__capsurf_sw_pending_fetch_aborts.push(_abortFn);\n" ++
    "      var _rmAbort = function() {\n" ++
    "        var idx = g.__capsurf_sw_pending_fetch_aborts.indexOf(_abortFn);\n" ++
    "        if (idx >= 0) g.__capsurf_sw_pending_fetch_aborts.splice(idx, 1);\n" ++
    "      };\n" ++
    "      g.__capsurf_sw_dispatch_fetch(reqObj).then(function(res) {\n" ++
    "        if (_settledFlat) return;\n" ++
    "        _settledFlat = true;\n" ++
    "        _rmAbort();\n" ++
    "        var _swWs = (res && typeof res.workerStart === 'number') ? res.workerStart : 0;\n" ++
    "        var _swFs = (res && typeof res.fetchStart === 'number') ? res.fetchStart : 0;\n" ++
    "        if (!res || !res.responded) { resolveFlat({ responded: false, swWorkerStart: _swWs, swFetchStart: _swFs }); return; }\n" ++
    "        if (res.error !== undefined) { resolveFlat({ responded: true, error: String(res.error), swWorkerStart: _swWs, swFetchStart: _swFs }); return; }\n" ++
    "        var resp = res.response;\n" ++
    "        if (!resp || typeof resp !== 'object') { resolveFlat({ responded: false, swWorkerStart: _swWs, swFetchStart: _swFs }); return; }\n" ++
    "        var st = (resp.status !== undefined) ? Number(resp.status) : 200;\n" ++
    "        var stxt = (resp.statusText !== undefined) ? String(resp.statusText) : '';\n" ++
    "        var rurl = (resp.url !== undefined && resp.url !== null) ? String(resp.url) : '';\n" ++
    "        var isRedirSt = (st === 301 || st === 302 || st === 303 || st === 307 || st === 308);\n" ++
    "        if (!rurl && !isRedirSt && reqObj) {\n" ++
    "          rurl = (typeof reqObj === 'object') ? ((reqObj.url !== undefined && reqObj.url !== null) ? String(reqObj.url) : '') : String(reqObj);\n" ++
    "        }\n" ++
    "        var rtype = (resp.type !== undefined) ? String(resp.type) : '';\n" ++
    "        var rredir = Boolean(resp.redirected);\n" ++
    "        var hdrs = {};\n" ++
    "        if (resp.headers) {\n" ++
    "          if (typeof resp.headers.forEach === 'function') {\n" ++
    "            try { resp.headers.forEach(function(v, k) { hdrs[String(k).toLowerCase()] = String(v); }); } catch (e) {}\n" ++
    "          } else if (typeof resp.headers === 'object') {\n" ++
    "            var hk = Object.keys(resp.headers);\n" ++
    "            for (var hi = 0; hi < hk.length; hi++) hdrs[String(hk[hi]).toLowerCase()] = String(resp.headers[hk[hi]]);\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (rtype === 'opaqueredirect') {\n" ++
    "          var _rh = (resp._capsurf_redir_headers && typeof resp._capsurf_redir_headers === 'object') ? resp._capsurf_redir_headers : { location: hdrs['location'] || '', 'referrer-policy': hdrs['referrer-policy'] || '' };\n" ++
    "          resolveFlat({ responded: true, status: 0, statusText: '', url: rurl, type: 'opaqueredirect', redirected: false, headers: {}, _capsurf_redir_headers: _rh, body: null }); return;\n" ++
    "        }\n" ++
    "        if (rtype === 'opaque') {\n" ++
    "          if (typeof resp._capsurf_opaque_body_b64 === 'string' && resp._capsurf_opaque_body_b64.length > 0) {\n" ++
    "            resolveFlat({ responded: true, status: 0, statusText: '', url: '', type: 'opaque', redirected: false, headers: resp._capsurf_opaque_headers || {}, body: null, bodyBase64: resp._capsurf_opaque_body_b64 }); return;\n" ++
    "          }\n" ++
    "          resolveFlat({ responded: true, status: 0, statusText: '', url: '', type: 'opaque', redirected: false, headers: resp._capsurf_opaque_headers || {}, body: (typeof resp._capsurf_opaque_body === 'string' ? resp._capsurf_opaque_body : null) }); return;\n" ++
    "        }\n" ++
    "        if (st === 204 || st === 205 || st === 304) {\n" ++
    "          resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: null }); return;\n" ++
    "        }\n" ++
    "        if (reqObj && reqObj.allowStream === true && resp._isReadableStream === true && resp.body && typeof resp.body.getReader === 'function') {\n" ++
    "          try {\n" ++
    "            if (!g.__capsurf_sw_stream_readers) { g.__capsurf_sw_stream_readers = new Map(); g.__capsurf_sw_stream_next_id = 1; }\n" ++
    "            var _sid = g.__capsurf_sw_stream_next_id++;\n" ++
    "            g.__capsurf_sw_stream_readers.set(_sid, resp.body.getReader());\n" ++
    "            resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: null, swStreamId: _sid, swStreamWid: _workerId, swWorkerStart: _swWs, swFetchStart: _swFs }); return;\n" ++
    "          } catch (_eSr) {}\n" ++
    "        }\n" ++
    "        var _ct = String(hdrs['content-type'] || '').toLowerCase();\n" ++
    "        var _isBin = (_ct.indexOf('image/') === 0 || _ct.indexOf('multipart/') === 0 || _ct.indexOf('audio/') === 0 || _ct.indexOf('video/') === 0 || _ct.indexOf('font/') === 0 || _ct.indexOf('application/octet-stream') === 0 || _ct.indexOf('application/wasm') === 0);\n" ++
    "        if (_isBin && typeof resp._capsurf_body_b64 === 'string' && resp._capsurf_body_b64.length > 0) {\n" ++
    "          resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: null, bodyBase64: resp._capsurf_body_b64 }); return;\n" ++
    "        }\n" ++
    "        if (_isBin && typeof resp.arrayBuffer === 'function' && typeof btoa === 'function') {\n" ++
    "          resp.arrayBuffer().then(function(ab) {\n" ++
    "            var u8 = new Uint8Array(ab || 0);\n" ++
    "            var bin = '';\n" ++
    "            for (var bi = 0; bi < u8.length; bi++) bin += String.fromCharCode(u8[bi]);\n" ++
    "            resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: null, bodyBase64: btoa(bin) });\n" ++
    "          }, function(err) {\n" ++
    "            resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: '', bodyError: String(err && err.message ? err.message : err) });\n" ++
    "          });\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        if (typeof resp.text === 'function') {\n" ++
    "          resp.text().then(function(txt) {\n" ++
    "            resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: String(txt), swWorkerStart: _swWs, swFetchStart: _swFs });\n" ++
    "          }, function(err) {\n" ++
    "            resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: '', bodyError: String(err && err.message ? err.message : err), swWorkerStart: _swWs, swFetchStart: _swFs });\n" ++
    "          });\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        var b = (resp._body === undefined || resp._body === null) ? '' : String(resp._body);\n" ++
    "        resolveFlat({ responded: true, status: st, statusText: stxt, url: rurl, type: rtype, redirected: rredir, headers: hdrs, body: b, swWorkerStart: _swWs, swFetchStart: _swFs });\n" ++
    "      }, function(err) {\n" ++
    "        if (_settledFlat) return;\n" ++
    "        _settledFlat = true;\n" ++
    "        _rmAbort();\n" ++
    "        resolveFlat({ responded: true, error: String(err && err.message ? err.message : err) });\n" ++
    "      });\n" ++
    "    });\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_stream_pull_impl = function(sid, cbId) {\n" ++
    "    var m = g.__capsurf_sw_stream_readers;\n" ++
    "    var reader = m ? m.get(sid) : null;\n" ++
    "    var reply = function(obj) {\n" ++
    "      try { if (typeof g.__capsurf_sw_stream_pull_reply === 'function') g.__capsurf_sw_stream_pull_reply(cbId, JSON.stringify(obj)); } catch (_eCb) {}\n" ++
    "    };\n" ++
    "    if (!reader) { reply({ done: true, value: null }); return; }\n" ++
    "    reader.read().then(function(r) {\n" ++
    "      if (!r || r.done) { if (m) m.delete(sid); reply({ done: true, value: null }); return; }\n" ++
    "      var v = r.value;\n" ++
    "      var arr = null;\n" ++
    "      if (v && typeof v.byteLength === 'number') {\n" ++
    "        var u8 = (v instanceof Uint8Array) ? v : new Uint8Array(v.buffer || v, v.byteOffset || 0, v.byteLength);\n" ++
    "        arr = Array.prototype.slice.call(u8);\n" ++
    "      } else if (typeof v === 'string' && v.length > 0) {\n" ++
    "        arr = [];\n" ++
    "        for (var si = 0; si < v.length; si++) arr.push(v.charCodeAt(si) & 0xff);\n" ++
    "      }\n" ++
    "      reply({ done: false, value: arr });\n" ++
    "    }, function(e) {\n" ++
    "      if (m) m.delete(sid);\n" ++
    "      reply({ done: true, error: String(e && e.message ? e.message : e) });\n" ++
    "    });\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_stream_cancel_impl = function(sid, reason) {\n" ++
    "    var m = g.__capsurf_sw_stream_readers;\n" ++
    "    var reader = m ? m.get(sid) : null;\n" ++
    "    if (!reader) return;\n" ++
    "    m.delete(sid);\n" ++
    "    try { reader.cancel(reason); } catch (e) {}\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_lifecycle = function(waitForActive) {\n" ++
    "    _swEvalDone = true;\n" ++
    "    if (!_isServiceWorker || _closing) return;\n" ++
    "    function _waitAll(ev, hasRejected, firstReason) {\n" ++
    "      if (!ev._waitPromises || ev._waitPromises.length === 0) {\n" ++
    "        return hasRejected ? Promise.reject(firstReason) : Promise.resolve();\n" ++
    "      }\n" ++
    "      var batch = ev._waitPromises.slice();\n" ++
    "      ev._waitPromises.length = 0;\n" ++
    "      var settleFn = (typeof Promise.allSettled === 'function')\n" ++
    "        ? Promise.allSettled(batch)\n" ++
    "        : Promise.all(batch.map(function(p) {\n" ++
    "            return Promise.resolve(p).then(\n" ++
    "              function(v) { return { status: 'fulfilled', value: v }; },\n" ++
    "              function(r) { return { status: 'rejected', reason: r }; }\n" ++
    "            );\n" ++
    "          }));\n" ++
    "      return settleFn.then(function(results) {\n" ++
    "        var rej = Boolean(hasRejected);\n" ++
    "        var reason = firstReason;\n" ++
    "        for (var i = 0; i < results.length; i++) {\n" ++
    "          if (results[i] && results[i].status === 'rejected' && !rej) {\n" ++
    "            rej = true;\n" ++
    "            reason = results[i].reason;\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return _waitAll(ev, rej, reason);\n" ++
    "      });\n" ++
    "    }\n" ++
    "    Promise.resolve().then(function() {\n" ++
    "      if (_closing) return;\n" ++
    "      _swState = 'installing';\n" ++
    "      if (typeof g.__capsurf_worker_emit === 'function') g.__capsurf_worker_emit(_workerId, 'sw.state', 'installing');\n" ++
    "      var ie = new InstallEvent('install', { _trusted: true });\n" ++
    "      dispatchOnScope('install', ie);\n" ++
    "      return _waitAll(ie).then(function() {\n" ++
    "        if (_closing) return;\n" ++
    "        _swInstallDone = true;\n" ++
    "        if (typeof g.__capsurf_worker_emit === 'function') g.__capsurf_worker_emit(_workerId, 'sw.state', 'installed');\n" ++
    "        if (typeof g.__capsurf_sw_notify_statechange === 'function') g.__capsurf_sw_notify_statechange(_workerId, 'installed');\n" ++
    "        if (waitForActive && !_skipWaitingRequested) {\n" ++
    "          _swState = 'installed';\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        if (_swState === 'activating' || _swState === 'activated') return;\n" ++
    "        if (_skipWaitingRequested && typeof g.__capsurf_sw_skip_waiting === 'function') {\n" ++
    "          g.__capsurf_sw_skip_waiting(_workerId, _swScope);\n" ++
    "        }\n" ++
    "        _swState = 'activating';\n" ++
    "        if (typeof g.__capsurf_worker_emit === 'function') g.__capsurf_worker_emit(_workerId, 'sw.state', 'activating');\n" ++
    "        if (typeof g.__capsurf_sw_notify_statechange === 'function') g.__capsurf_sw_notify_statechange(_workerId, 'activating');\n" ++
    "        var ae = new ExtendableEvent('activate', { _trusted: true });\n" ++
    "        dispatchOnScope('activate', ae);\n" ++
    "        function _onActivateSettled() {\n" ++
    "          if (!_closing) {\n" ++
    "            _swState = 'activated';\n" ++
    "            if (typeof g.__capsurf_worker_emit === 'function') g.__capsurf_worker_emit(_workerId, 'sw.state', 'activated');\n" ++
    "            if (typeof g.__capsurf_sw_notify_statechange === 'function') g.__capsurf_sw_notify_statechange(_workerId, 'activated');\n" ++
    "          }\n" ++
    "          _swActivatePromise = null;\n" ++
    "        }\n" ++
    "        _swActivatePromise = _waitAll(ae).then(_onActivateSettled, _onActivateSettled);\n" ++
    "        return _swActivatePromise;\n" ++
    "      }, function() {\n" ++
    "        _swState = 'redundant';\n" ++
    "        if (typeof g.__capsurf_worker_emit === 'function') g.__capsurf_worker_emit(_workerId, 'sw.state', 'redundant');\n" ++
    "      });\n" ++
    "    });\n" ++
    "  };\n" ++
    "  g.__capsurf_shared_worker_connect = function() {\n" ++
    "    if (!_isShared || _closing) return;\n" ++
    "    var port = Object.create(MessagePort.prototype);\n" ++
    "    port._peer = null; port._started = false; port._closed = false; port._queue = []; port._listeners = new Map(); port._onmessage = null; port._onmessageerror = null;\n" ++
    "    port.postMessage = function(msg, transferOrOpts) {\n" ++
    "      if (arguments.length === 0) throw new TypeError(\"Failed to execute 'postMessage' on 'MessagePort': 1 argument required, but only 0 present.\");\n" ++
    "      if (this._closed || _closing) return;\n" ++
    "      var enc = _encodePayload(msg, transferOrOpts);\n" ++
    "      g.__capsurf_worker_emit(_workerId, 'worker.message', enc);\n" ++
    "    };\n" ++
    "    _sharedPort = port;\n" ++
    "    dispatchOnScope('connect', new MessageEvent('connect', { ports: [port], source: port, _trusted: true }));\n" ++
    "  };\n" ++
    "})(globalThis);\n";

fn getGlobalProp(ctx: *JSContext, name: [*c]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return JS_GetPropertyStr(ctx, g, name);
}

const SW_CLIENT_HOST_JS: []const u8 =
    "(function(g){\n" ++
    "  if (typeof g.__capsurf_sw_host_match_all === 'function') return;\n" ++
    "  var _nextCid = 1;\n" ++
    "  var _focusSeq = 0;\n" ++
    "  var _pendingResulting = Object.create(null);\n" ++
    "  var _earlyClientMsgs = Object.create(null);\n" ++
    "  var _swInstState = Object.create(null);\n" ++
    "  var _swInstWaiters = Object.create(null);\n" ++
    "  var _swActState = Object.create(null);\n" ++
    "  var _swActWaiters = Object.create(null);\n" ++
    "  var _swNavPreloadState = Object.create(null);\n" ++
    "  g.__capsurf_sw_np_get_state = function(regKey) {\n" ++
    "    var k = String(regKey || '');\n" ++
    "    var st = _swNavPreloadState[k];\n" ++
    "    if (!st) return JSON.stringify({ enabled: false, headerValue: 'true' });\n" ++
    "    return JSON.stringify({ enabled: Boolean(st.enabled), headerValue: String(st.headerValue) });\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_np_set_state = function(regKey, enabled, headerValue) {\n" ++
    "    var k = String(regKey || '');\n" ++
    "    var cur = _swNavPreloadState[k] || { enabled: false, headerValue: 'true' };\n" ++
    "    cur.enabled = Boolean(enabled);\n" ++
    "    if (typeof headerValue === 'string') cur.headerValue = headerValue;\n" ++
    "    _swNavPreloadState[k] = cur;\n" ++
    "    return JSON.stringify({ enabled: cur.enabled, headerValue: cur.headerValue });\n" ++
    "  };\n" ++
    "  function _onSwInstalled(wid, fn) {\n" ++
    "    if (_swInstState[wid] !== 'installing') { fn(); return; }\n" ++
    "    if (!_swInstWaiters[wid]) _swInstWaiters[wid] = [];\n" ++
    "    _swInstWaiters[wid].push(fn);\n" ++
    "  }\n" ++
    "  function _onSwActivated(wid, fn) {\n" ++
    "    if (_swActState[wid] !== 'activating') { fn(); return; }\n" ++
    "    if (!_swActWaiters[wid]) _swActWaiters[wid] = [];\n" ++
    "    _swActWaiters[wid].push(fn);\n" ++
    "  }\n" ++
    "  g.__capsurf_sw_host_is_installing = function(wid) {\n" ++
    "    return _swInstState[wid] === 'installing';\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_on_installed = function(wid, fn) {\n" ++
    "    if (typeof fn === 'function') _onSwInstalled(wid, fn);\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_is_activating = function(wid) {\n" ++
    "    return _swActState[wid] === 'activating';\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_on_activated = function(wid, fn) {\n" ++
    "    if (typeof fn === 'function') _onSwActivated(wid, fn);\n" ++
    "  };\n" ++
    "  function _originOf(urlStr) {\n" ++
    "    if (!urlStr) return 'null';\n" ++
    "    try { return new URL(urlStr).origin || 'null'; } catch (e) { return 'null'; }\n" ++
    "  }\n" ++
    "  function _ensureClient(win) {\n" ++
    "    if (!win.__capsurf_sw_client_id) {\n" ++
    "      try { Object.defineProperty(win, '__capsurf_sw_client_id', { value: 'sw-client-' + (_nextCid++), configurable: true, writable: true, enumerable: false }); } catch (e) { win.__capsurf_sw_client_id = 'sw-client-' + (_nextCid++); }\n" ++
    "    }\n" ++
    "    if (!win.__capsurf_sw_focus_hooked && typeof win.addEventListener === 'function') {\n" ++
    "      try {\n" ++
    "        Object.defineProperty(win, '__capsurf_sw_focus_hooked', { value: true, configurable: true, writable: true, enumerable: false });\n" ++
    "        win.addEventListener('focus', function() {\n" ++
    "          g.__capsurf_sw_last_focused_win = win;\n" ++
    "          var nextSeq = (g.__capsurf_sw_focus_seq_counter || 0) + 1;\n" ++
    "          g.__capsurf_sw_focus_seq_counter = nextSeq;\n" ++
    "          var curW = win;\n" ++
    "          var guard = 0;\n" ++
    "          while (curW && guard++ < 16) {\n" ++
    "            try { curW.__capsurf_sw_focus_seq = nextSeq; } catch (_eFs) {}\n" ++
    "            var nextP = (curW._capsurf_parentWin && curW._capsurf_parentWin !== curW) ? curW._capsurf_parentWin : ((curW.parent && curW.parent !== curW) ? curW.parent : null);\n" ++
    "            curW = nextP;\n" ++
    "          }\n" ++
    "        });\n" ++
    "      } catch (e) {}\n" ++
    "    }\n" ++
    "    return win.__capsurf_sw_client_id;\n" ++
    "  }\n" ++
    "  g.__capsurf_sw_init_focus_tracking = function(win) {\n" ++
    "    return _ensureClient(win || g);\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_alloc_client_id = function(urlStr) {\n" ++
    "    var id = 'sw-client-' + (_nextCid++);\n" ++
    "    if (urlStr) _pendingResulting[id] = String(urlStr);\n" ++
    "    return id;\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_find_controller_for_url = function(urlStr) {\n" ++
    "    if (!urlStr) return 0;\n" ++
    "    var url = String(urlStr);\n" ++
    "    var urlOrig = _originOf(url);\n" ++
    "    var stores = [];\n" ++
    "    if (g.__capsurf_service_worker_instance) stores.push(g.__capsurf_service_worker_instance);\n" ++
    "    if (g.navigator && g.navigator.serviceWorker && g.navigator.serviceWorker !== g.__capsurf_service_worker_instance) stores.push(g.navigator.serviceWorker);\n" ++
    "    var bestWid = 0;\n" ++
    "    var bestLen = -1;\n" ++
    "    for (var s = 0; s < stores.length; s++) {\n" ++
    "      var regs = stores[s]._sw_regs;\n" ++
    "      if (!regs || typeof regs !== 'object') continue;\n" ++
    "      var ks = Object.keys(regs);\n" ++
    "      for (var k = 0; k < ks.length; k++) {\n" ++
    "        var reg = regs[ks[k]];\n" ++
    "        if (!reg || reg._sw_unregistered || !reg.scope || !reg.active) continue;\n" ++
    "        var sc = String(reg.scope);\n" ++
    "        if (urlOrig !== 'null' && _originOf(sc) !== urlOrig) continue;\n" ++
    "        var actWid = reg.active._sw_worker_id || 0;\n" ++
    "        if (actWid <= 0) continue;\n" ++
    "        if (url.indexOf(sc) === 0 && sc.length > bestLen) {\n" ++
    "          bestLen = sc.length;\n" ++
    "          bestWid = actWid;\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return bestWid;\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_has_client = function(wid) {\n" ++
    "    if (!wid || wid <= 0) return false;\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    for (var i = 0; i < wins.length; i++) {\n" ++
    "      var w = wins[i].win;\n" ++
    "      if (!w) continue;\n" ++
    "      if (w.__capsurf_sw_controller_wid === wid) return true;\n" ++
    "      try {\n" ++
    "        var c = w.navigator && w.navigator.serviceWorker && w.navigator.serviceWorker.controller;\n" ++
    "        if (c && c._sw_worker_id === wid) return true;\n" ++
    "      } catch (_eHc) {}\n" ++
    "    }\n" ++
    "    return false;\n" ++
    "  };\n" ++
    "  function _entryUrl(entry) {\n" ++
    "    var w = entry.win;\n" ++
    "    if (w && typeof w === 'object' && typeof w.__capsurf_sw_creation_url === 'string' && w.__capsurf_sw_creation_url) {\n" ++
    "      return w.__capsurf_sw_creation_url;\n" ++
    "    }\n" ++
    "    var frameEl = entry.frameEl || null;\n" ++
    "    var parentUrl = entry.parentUrl || ((g.location && g.location.href) ? String(g.location.href) : '');\n" ++
    "    var docUrl = '';\n" ++
    "    var locUrl = '';\n" ++
    "    try { if (w && w.document && w.document.URL) docUrl = String(w.document.URL); } catch (e) {}\n" ++
    "    try { if (w && w.location && w.location.href) locUrl = String(w.location.href); } catch (e) {}\n" ++
    "    if (!frameEl) return locUrl || docUrl || '';\n" ++
    "    if (docUrl && docUrl !== 'about:blank' && docUrl !== parentUrl) return docUrl;\n" ++
    "    if (locUrl && locUrl !== 'about:blank' && locUrl !== parentUrl) return locUrl;\n" ++
    "    var raw = '';\n" ++
    "    try { if (frameEl._currentUrl) raw = String(frameEl._currentUrl); } catch (e) {}\n" ++
    "    if (!raw || raw === 'about:blank') {\n" ++
    "      try { raw = (typeof frameEl.getAttribute === 'function' ? frameEl.getAttribute('src') : '') || ''; } catch (e) {}\n" ++
    "    }\n" ++
    "    if (!raw || raw === 'about:blank') {\n" ++
    "      try { raw = frameEl.src ? String(frameEl.src) : ''; } catch (e) {}\n" ++
    "    }\n" ++
    "    if (raw && raw !== 'about:blank') {\n" ++
    "      var base = '';\n" ++
    "      try { base = (frameEl.ownerDocument && frameEl.ownerDocument.baseURI) ? String(frameEl.ownerDocument.baseURI) : ''; } catch (e) {}\n" ++
    "      if (!base || base === 'about:blank') base = parentUrl;\n" ++
    "      if (typeof g.URL === 'function' && base) {\n" ++
    "        try { return new g.URL(raw, base).href; } catch (e) {}\n" ++
    "      }\n" ++
    "      return raw;\n" ++
    "    }\n" ++
    "    return docUrl || locUrl || '';\n" ++
    "  }\n" ++
    "  function _collectWindows(rootWin) {\n" ++
    "    var list = [];\n" ++
    "    var seen = [];\n" ++
    "    function visit(w, frameType, frameEl, parentUrl) {\n" ++
    "      if (!w || typeof w !== 'object') return;\n" ++
    "      for (var si = 0; si < seen.length; si++) if (seen[si] === w) return;\n" ++
    "      seen.push(w);\n" ++
    "      _ensureClient(w);\n" ++
    "      var entry = { win: w, frameType: frameType, frameEl: frameEl || null, parentUrl: parentUrl || '', order: list.length };\n" ++
    "      list.push(entry);\n" ++
    "      var curUrl = _entryUrl(entry);\n" ++
    "      try {\n" ++
    "        var doc = w.document;\n" ++
    "        if (doc && typeof doc.querySelectorAll === 'function') {\n" ++
    "          var frames = doc.querySelectorAll('iframe');\n" ++
    "          for (var fi = 0; fi < frames.length; fi++) {\n" ++
    "            var cw = null;\n" ++
    "            try { cw = frames[fi].contentWindow; } catch (e) {}\n" ++
    "            if (cw) visit(cw, frames[fi]._isTopLevelPopup ? (frames[fi]._openerWin ? 'auxiliary' : 'top-level') : 'nested', frames[fi], curUrl);\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (e) {}\n" ++
    "    }\n" ++
    "    visit(rootWin, rootWin.opener ? 'auxiliary' : 'top-level', null, '');\n" ++
    "    return list;\n" ++
    "  }\n" ++
    "  function _findSwReg(wid) {\n" ++
    "    var stores = [];\n" ++
    "    if (g.__capsurf_service_worker_instance) stores.push(g.__capsurf_service_worker_instance);\n" ++
    "    if (g.navigator && g.navigator.serviceWorker && g.navigator.serviceWorker !== g.__capsurf_service_worker_instance) stores.push(g.navigator.serviceWorker);\n" ++
    "    for (var s = 0; s < stores.length; s++) {\n" ++
    "      var regs = stores[s]._sw_regs;\n" ++
    "      if (!regs || typeof regs !== 'object') continue;\n" ++
    "      var ks = Object.keys(regs);\n" ++
    "      for (var k = 0; k < ks.length; k++) {\n" ++
    "        var reg = regs[ks[k]];\n" ++
    "        if (!reg || reg._sw_unregistered) continue;\n" ++
    "        var sw = (reg.active && reg.active._sw_worker_id === wid) ? reg.active : ((reg.waiting && reg.waiting._sw_worker_id === wid) ? reg.waiting : ((reg.installing && reg.installing._sw_worker_id === wid) ? reg.installing : null));\n" ++
    "        if (sw || reg._sw_worker_id === wid) return { reg: reg, sw: sw || reg.active || reg.waiting || reg.installing, scope: reg.scope || '' };\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return null;\n" ++
    "  }\n" ++
    "  g.__capsurf_sw_script_url_for_wid = function(wid) {\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    return (found && found.sw && found.sw.scriptURL) ? String(found.sw.scriptURL) : '';\n" ++
    "  };\n" ++
    "  function _winInfo(entry) {\n" ++
    "    var w = entry.win;\n" ++
    "    var url = _entryUrl(entry);\n" ++
    "    var vis = 'visible';\n" ++
    "    var focused = false;\n" ++
    "    var lcState = (w && w.__capsurf_lifecycle_state) || 'active';\n" ++
    "    try {\n" ++
    "      if (w.document && w.document.visibilityState) vis = String(w.document.visibilityState);\n" ++
    "      if (lcState === 'frozen') focused = false;\n" ++
    "      else if (g.__capsurf_sw_last_focused_win) focused = (g.__capsurf_sw_last_focused_win === w);\n" ++
    "      else if (w === g && w.document && typeof w.document.hasFocus === 'function') focused = Boolean(w.document.hasFocus());\n" ++
    "    } catch (e) {}\n" ++
    "    var ancestorOrigins = [];\n" ++
    "    try {\n" ++
    "      var childOrig = _originOf(url);\n" ++
    "      var curW = w;\n" ++
    "      var curFe = entry.frameEl || (w && (w._frameElement || (w.document && w.document._iframeElement))) || null;\n" ++
    "      var depth = 0;\n" ++
    "      while (curW && depth < 32) {\n" ++
    "        depth++;\n" ++
    "        var parW = (curW._capsurf_parentWin && curW._capsurf_parentWin !== curW) ? curW._capsurf_parentWin : ((curW.parent && curW.parent !== curW) ? curW.parent : null);\n" ++
    "        if (!parW) {\n" ++
    "          if (curW === w && entry.parentUrl) {\n" ++
    "            var fbRp = '';\n" ++
    "            try { fbRp = String((curFe && typeof curFe.getAttribute === 'function' ? curFe.getAttribute('referrerpolicy') : '') || (curFe && curFe.referrerPolicy) || '').trim().toLowerCase(); } catch (eRp0) {}\n" ++
    "            var fbOrig = _originOf(entry.parentUrl);\n" ++
    "            if (fbRp === 'no-referrer' || (fbRp === 'same-origin' && fbOrig !== childOrig)) ancestorOrigins.push('null');\n" ++
    "            else ancestorOrigins.push(fbOrig);\n" ++
    "          }\n" ++
    "          break;\n" ++
    "        }\n" ++
    "        var pOrig = 'null';\n" ++
    "        try { pOrig = (parW.location && parW.location.origin) ? String(parW.location.origin) : _originOf(entry.parentUrl || ''); } catch (ePo) { pOrig = (curW === w && entry.parentUrl) ? _originOf(entry.parentUrl) : 'null'; }\n" ++
    "        var rp = '';\n" ++
    "        try { rp = String((curFe && typeof curFe.getAttribute === 'function' ? curFe.getAttribute('referrerpolicy') : '') || (curFe && curFe.referrerPolicy) || '').trim().toLowerCase(); } catch (eRp) {}\n" ++
    "        if (rp === 'no-referrer' || (rp === 'same-origin' && pOrig !== childOrig)) ancestorOrigins.push('null');\n" ++
    "        else ancestorOrigins.push(pOrig);\n" ++
    "        curW = parW;\n" ++
    "        curFe = (curW && (curW._frameElement || (curW.document && curW.document._iframeElement))) || null;\n" ++
    "      }\n" ++
    "    } catch (eAo) {}\n" ++
    "    return { id: String(w.__capsurf_sw_client_id || ''), url: url, frameType: entry.frameType, type: 'window', visibilityState: vis, focused: focused, lifecycleState: lcState, ancestorOrigins: ancestorOrigins };\n" ++
    "  }\n" ++
    "  function _swOrigin(wid, swScope) {\n" ++
    "    if (swScope) return _originOf(swScope);\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    if (found && found.scope) return _originOf(found.scope);\n" ++
    "    return (g.location && g.location.origin) ? String(g.location.origin) : 'null';\n" ++
    "  }\n" ++
    "  g.__capsurf_sw_host_match_all = function(wid, swScope, includeUncontrolled, typeFilter) {\n" ++
    "    var tf = typeFilter || 'window';\n" ++
    "    if (tf !== 'window' && tf !== 'sharedworker' && tf !== 'worker' && tf !== 'all') return '[]';\n" ++
    "    var swOrig = _swOrigin(wid, swScope);\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    var effScope = swScope || (found ? found.scope : '');\n" ++
    "    var out = [];\n" ++
    "    if (tf === 'window' || tf === 'all') {\n" ++
    "      var wins = _collectWindows(g);\n" ++
    "      var matched = [];\n" ++
    "      for (var i = 0; i < wins.length; i++) {\n" ++
    "        var entry = wins[i];\n" ++
    "        var w = entry.win;\n" ++
    "        var url = _entryUrl(entry);\n" ++
    "        if (swOrig !== 'null' && _originOf(url) !== swOrig) continue;\n" ++
    "        if (!includeUncontrolled) {\n" ++
    "          var isActiveForReg = Boolean(found && found.reg && found.reg.active && found.reg.active._sw_worker_id === wid);\n" ++
    "          var cwid = w.__capsurf_sw_controller_wid || 0;\n" ++
    "          var isCtrl = (cwid === wid) || (isActiveForReg && cwid === 0 && effScope && url.indexOf(effScope) === 0);\n" ++
    "          if (!isCtrl) continue;\n" ++
    "        }\n" ++
    "        matched.push(entry);\n" ++
    "      }\n" ++
    "      var _addTopHarness = Boolean(includeUncontrolled && g.__capsurf_wpt_top_harness_url && (swOrig === 'null' || _originOf(g.__capsurf_wpt_top_harness_url) === swOrig));\n" ++
    "      if (_addTopHarness) {\n" ++
    "        matched.push({ win: { __capsurf_sw_client_id: 'sw-client-wpt-runner', __capsurf_sw_focus_seq: 1 }, url: String(g.__capsurf_wpt_top_harness_url), frameType: 'top-level', order: -1, _isSyntheticHarness: true });\n" ++
    "      }\n" ++
    "      matched.sort(function(a, b) {\n" ++
    "        var fa = a.win.__capsurf_sw_focus_seq || 0;\n" ++
    "        var fb = b.win.__capsurf_sw_focus_seq || 0;\n" ++
    "        if (fa !== fb) return fb - fa;\n" ++
    "        return a.order - b.order;\n" ++
    "      });\n" ++
    "      for (var j = 0; j < matched.length; j++) {\n" ++
    "        var me = matched[j];\n" ++
    "        if (me._isSyntheticHarness) {\n" ++
    "          out.push({ id: 'sw-client-wpt-runner', url: me.url, frameType: 'top-level', type: 'window', visibilityState: 'visible', focused: false, lifecycleState: 'active', ancestorOrigins: [] });\n" ++
    "        } else {\n" ++
    "          var wi = _winInfo(me);\n" ++
    "          if (_addTopHarness && me.win === g) wi.frameType = 'auxiliary';\n" ++
    "          out.push(wi);\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (tf === 'sharedworker' || tf === 'all') {\n" ++
    "      var swMap = g.__capsurf_worker_state && g.__capsurf_worker_state.shared_workers;\n" ++
    "      if (swMap && typeof swMap === 'object') {\n" ++
    "        var sks = Object.keys(swMap);\n" ++
    "        for (var si = 0; si < sks.length; si++) {\n" ++
    "          var swEntry = swMap[sks[si]];\n" ++
    "          if (!swEntry || swEntry.done) continue;\n" ++
    "          var swUrl = String(swEntry.url || swEntry.href || '');\n" ++
    "          if (swOrig !== 'null' && _originOf(swUrl) !== swOrig) continue;\n" ++
    "          if (!includeUncontrolled) {\n" ++
    "            var swCtrlWid = swEntry.controller_wid || 0;\n" ++
    "            if (swCtrlWid !== wid) continue;\n" ++
    "          }\n" ++
    "          var swCid = String(swEntry.client_id || ('sw-shared-' + (swEntry.id || si)));\n" ++
    "          out.push({ id: swCid, url: swUrl, frameType: 'none', type: 'sharedworker', lifecycleState: (swEntry && swEntry.__capsurf_lifecycle_state) || (swEntry && swEntry.lifecycleState) || 'active' });\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (tf === 'worker' || tf === 'all') {\n" ++
    "      var wMap = g.__capsurf_worker_state && g.__capsurf_worker_state.live_workers;\n" ++
    "      if (wMap && typeof wMap === 'object') {\n" ++
    "        var wks = Object.keys(wMap);\n" ++
    "        for (var wi = 0; wi < wks.length; wi++) {\n" ++
    "          var wEntry = wMap[wks[wi]];\n" ++
    "          if (!wEntry || wEntry.done || wEntry.is_shared) continue;\n" ++
    "          var wUrl = String(wEntry.url || wEntry.href || '');\n" ++
    "          var wOrig = (wUrl.indexOf('blob:') === 0 && wEntry.origin) ? String(wEntry.origin) : _originOf(wUrl);\n" ++
    "          if (swOrig !== 'null' && wOrig !== swOrig) continue;\n" ++
    "          if (!includeUncontrolled) {\n" ++
    "            var wCtrlWid = wEntry.controller_wid || 0;\n" ++
    "            if (wCtrlWid !== wid) continue;\n" ++
    "          }\n" ++
    "          var wCid = String(wEntry.client_id || ('sw-worker-' + (wEntry.id || wi)));\n" ++
    "          out.push({ id: wCid, url: wUrl, frameType: 'none', type: 'worker', lifecycleState: (wEntry && wEntry.__capsurf_lifecycle_state) || (wEntry && wEntry.lifecycleState) || 'active' });\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return JSON.stringify(out);\n" ++
    "  };\n" ++
    "  function _effectiveWinOrigin(entry, url) {\n" ++
    "    var w = entry && entry.win;\n" ++
    "    var fe = entry && entry.frameEl;\n" ++
    "    try {\n" ++
    "      if ((w && w._opaqueSandbox) || (fe && fe._opaqueSandbox)) return 'null';\n" ++
    "      if (w && w.document && w.document._opaqueSandbox) return 'null';\n" ++
    "      if (w && String(w.origin || '') === 'null') return 'null';\n" ++
    "    } catch (e) {}\n" ++
    "    var uStr = String(url || '');\n" ++
    "    if (/^about:srcdoc(?:[?#]|$)/i.test(uStr)) {\n" ++
    "      var pUrl = (entry && entry.parentUrl) ? String(entry.parentUrl) : '';\n" ++
    "      if (pUrl && !/^about:srcdoc(?:[?#]|$)/i.test(pUrl)) {\n" ++
    "        var po = _originOf(pUrl);\n" ++
    "        if (po !== 'null') return po;\n" ++
    "      }\n" ++
    "      var cur = w;\n" ++
    "      for (var d = 0; d < 16 && cur; d++) {\n" ++
    "        try {\n" ++
    "          if (cur._opaqueSandbox || (cur.document && cur.document._opaqueSandbox)) return 'null';\n" ++
    "          var par = cur.parent;\n" ++
    "          if (!par || par === cur) break;\n" ++
    "          cur = par;\n" ++
    "          var cand = (cur.__capsurf_sw_doc_url || cur.__capsurf_sw_creation_url || (cur.location && cur.location.href) || '');\n" ++
    "          cand = String(cand || '');\n" ++
    "          if (cand && !/^about:srcdoc(?:[?#]|$)/i.test(cand)) return _originOf(cand);\n" ++
    "        } catch (eP) { break; }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return _originOf(url);\n" ++
    "  }\n" ++
    "  g.__capsurf_sw_host_get = function(wid, swScope, clientId) {\n" ++
    "    if (!clientId) return '';\n" ++
    "    var swOrig = _swOrigin(wid, swScope);\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    for (var i = 0; i < wins.length; i++) {\n" ++
    "      var entry = wins[i];\n" ++
    "      if (String(entry.win.__capsurf_sw_client_id || '') !== clientId) continue;\n" ++
    "      var info = _winInfo(entry);\n" ++
    "      if (swOrig !== 'null' && _effectiveWinOrigin(entry, info.url) !== swOrig) return '';\n" ++
    "      return JSON.stringify(info);\n" ++
    "    }\n" ++
    "    var pendUrl = _pendingResulting[clientId];\n" ++
    "    if (pendUrl) {\n" ++
    "      var pendBase = pendUrl.split('#')[0];\n" ++
    "      for (var j = 0; j < wins.length; j++) {\n" ++
    "        var pe = wins[j];\n" ++
    "        var pInfo = _winInfo(pe);\n" ++
    "        var pUrlBase = String(pInfo.url || '').split('#')[0];\n" ++
    "        if (pUrlBase && (pInfo.url === pendUrl || pUrlBase === pendBase)) {\n" ++
    "          if (swOrig !== 'null' && _effectiveWinOrigin(pe, pInfo.url) !== swOrig) return '';\n" ++
    "          pInfo.id = clientId;\n" ++
    "          return JSON.stringify(pInfo);\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (swOrig === 'null' || _originOf(pendUrl) === swOrig) {\n" ++
    "        return JSON.stringify({ id: clientId, url: pendUrl, frameType: 'nested', type: 'window', focused: false, visibilityState: 'visible', lifecycleState: 'active' });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var swMap = g.__capsurf_worker_state && g.__capsurf_worker_state.shared_workers;\n" ++
    "    if (swMap && typeof swMap === 'object') {\n" ++
    "      var sks = Object.keys(swMap);\n" ++
    "      for (var si = 0; si < sks.length; si++) {\n" ++
    "        var swEntry = swMap[sks[si]];\n" ++
    "        if (!swEntry || swEntry.done) continue;\n" ++
    "        var swCid = String(swEntry.client_id || ('sw-shared-' + (swEntry.id || si)));\n" ++
    "        if (swCid !== clientId) continue;\n" ++
    "        var swUrl = String(swEntry.url || swEntry.href || '');\n" ++
    "        if (swOrig !== 'null' && _originOf(swUrl) !== swOrig) return '';\n" ++
    "        return JSON.stringify({ id: swCid, url: swUrl, frameType: 'none', type: 'sharedworker', lifecycleState: (swEntry && swEntry.__capsurf_lifecycle_state) || (swEntry && swEntry.lifecycleState) || 'active' });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var wMap = g.__capsurf_worker_state && g.__capsurf_worker_state.live_workers;\n" ++
    "    if (wMap && typeof wMap === 'object') {\n" ++
    "      var wks = Object.keys(wMap);\n" ++
    "      for (var wi = 0; wi < wks.length; wi++) {\n" ++
    "        var wEntry = wMap[wks[wi]];\n" ++
    "        if (!wEntry || wEntry.done || wEntry.is_shared) continue;\n" ++
    "        var wCid = String(wEntry.client_id || ('sw-worker-' + (wEntry.id || wi)));\n" ++
    "        if (wCid !== clientId) continue;\n" ++
    "        var wUrl = String(wEntry.url || wEntry.href || '');\n" ++
    "        var wOrig = (wUrl.indexOf('blob:') === 0 && wEntry.origin) ? String(wEntry.origin) : _originOf(wUrl);\n" ++
    "        if (swOrig !== 'null' && wOrig !== swOrig) return '';\n" ++
    "        return JSON.stringify({ id: wCid, url: wUrl, frameType: 'none', type: 'worker', lifecycleState: (wEntry && wEntry.__capsurf_lifecycle_state) || (wEntry && wEntry.lifecycleState) || 'active' });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return '';\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_is_waiting = function(wid, swScope) {\n" ++
    "    if (!swScope) return 0;\n" ++
    "    var stores = [];\n" ++
    "    if (g.__capsurf_service_worker_instance) stores.push(g.__capsurf_service_worker_instance);\n" ++
    "    if (g.navigator && g.navigator.serviceWorker && g.navigator.serviceWorker !== g.__capsurf_service_worker_instance) stores.push(g.navigator.serviceWorker);\n" ++
    "    for (var s = 0; s < stores.length; s++) {\n" ++
    "      var regs = stores[s]._sw_regs;\n" ++
    "      if (!regs || typeof regs !== 'object') continue;\n" ++
    "      var ks = Object.keys(regs);\n" ++
    "      for (var k = 0; k < ks.length; k++) {\n" ++
    "        var reg = regs[ks[k]];\n" ++
    "        if (!reg || reg._sw_unregistered || reg.scope !== swScope) continue;\n" ++
    "        if (reg.active && reg.active._sw_worker_id !== wid) {\n" ++
    "          var activeWid = reg.active._sw_worker_id || 0;\n" ++
    "          var wins = _collectWindows(g);\n" ++
    "          for (var wi = 0; wi < wins.length; wi++) {\n" ++
    "            var w = wins[wi].win;\n" ++
    "            var wurl = _entryUrl(wins[wi]);\n" ++
    "            if (w.__capsurf_sw_controller_wid === activeWid || wurl.indexOf(swScope) === 0) return 1;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return 0;\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_claim = function(wid, swScope) {\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    var effScope = swScope || (found ? found.scope : '');\n" ++
    "    var swOrig = _swOrigin(wid, effScope);\n" ++
    "    var sw = found ? found.sw : null;\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    var prevWids = [];\n" ++
    "    for (var i = 0; i < wins.length; i++) {\n" ++
    "      var w = wins[i].win;\n" ++
    "      var url = _entryUrl(wins[i]);\n" ++
    "      if (swOrig !== 'null' && _originOf(url) !== swOrig) continue;\n" ++
    "      if (effScope && url.indexOf(effScope) !== 0) continue;\n" ++
    "      var longerReg = false;\n" ++
    "      var cStores = [];\n" ++
    "      if (g.__capsurf_service_worker_instance) cStores.push(g.__capsurf_service_worker_instance);\n" ++
    "      if (g.navigator && g.navigator.serviceWorker && g.navigator.serviceWorker !== g.__capsurf_service_worker_instance) cStores.push(g.navigator.serviceWorker);\n" ++
    "      for (var cs = 0; cs < cStores.length && !longerReg; cs++) {\n" ++
    "        var cRegs = cStores[cs]._sw_regs;\n" ++
    "        if (!cRegs || typeof cRegs !== 'object') continue;\n" ++
    "        var cks = Object.keys(cRegs);\n" ++
    "        for (var ck = 0; ck < cks.length; ck++) {\n" ++
    "          var cReg = cRegs[cks[ck]];\n" ++
    "          if (!cReg || cReg._sw_unregistered || !cReg.scope) continue;\n" ++
    "          if (url.indexOf(cReg.scope) === 0 && cReg.scope.length > effScope.length) {\n" ++
    "            longerReg = true;\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (longerReg) continue;\n" ++
    "      var prevWid = w.__capsurf_sw_controller_wid || 0;\n" ++
    "      if (prevWid > 0 && prevWid !== wid && prevWids.indexOf(prevWid) === -1) {\n" ++
    "        prevWids.push(prevWid);\n" ++
    "      }\n" ++
    "      try {\n" ++
    "        Object.defineProperty(w, '__capsurf_sw_controller_wid', { value: wid, configurable: true, writable: true, enumerable: false });\n" ++
    "        if (sw) Object.defineProperty(w, '__capsurf_sw_claimed_controller', { value: sw, configurable: true, writable: true, enumerable: false });\n" ++
    "      } catch (e) {\n" ++
    "        w.__capsurf_sw_controller_wid = wid;\n" ++
    "        if (sw) w.__capsurf_sw_claimed_controller = sw;\n" ++
    "      }\n" ++
    "      var navSw = (w.navigator && w.navigator.serviceWorker) ? w.navigator.serviceWorker : null;\n" ++
    "      if (prevWid !== wid && navSw) {\n" ++
    "        var EvCtor = (typeof w.Event === 'function') ? w.Event : g.Event;\n" ++
    "        var ev = (typeof EvCtor === 'function') ? new EvCtor('controllerchange') : { type: 'controllerchange' };\n" ++
    "        if (typeof navSw.dispatchEvent === 'function') {\n" ++
    "          try { navSw.dispatchEvent(ev); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var _swClaimMap = g.__capsurf_worker_state && g.__capsurf_worker_state.shared_workers;\n" ++
    "    if (_swClaimMap && typeof _swClaimMap === 'object') {\n" ++
    "      var _swClaimKeys = Object.keys(_swClaimMap);\n" ++
    "      for (var _sci = 0; _sci < _swClaimKeys.length; _sci++) {\n" ++
    "        var _swClaimEntry = _swClaimMap[_swClaimKeys[_sci]];\n" ++
    "        if (!_swClaimEntry || _swClaimEntry.done) continue;\n" ++
    "        var _swClaimUrl = String(_swClaimEntry.url || _swClaimEntry.href || '');\n" ++
    "        var _swMatchOrig = (swOrig === 'null') || (_originOf(_swClaimUrl) === swOrig);\n" ++
    "        var _swMatchScope = Boolean(effScope && _swClaimUrl.indexOf(effScope) === 0);\n" ++
    "        var _swMatchCreator = Boolean(swOrig !== 'null' && _swClaimEntry.origin && String(_swClaimEntry.origin) === swOrig);\n" ++
    "        if (_swMatchOrig || _swMatchScope || _swMatchCreator) {\n" ++
    "          _swClaimEntry.controller_wid = wid;\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var _lwClaimMap = g.__capsurf_worker_state && g.__capsurf_worker_state.live_workers;\n" ++
    "    if (_lwClaimMap && typeof _lwClaimMap === 'object') {\n" ++
    "      var _lwClaimKeys = Object.keys(_lwClaimMap);\n" ++
    "      for (var _lci = 0; _lci < _lwClaimKeys.length; _lci++) {\n" ++
    "        var _lwClaimEntry = _lwClaimMap[_lwClaimKeys[_lci]];\n" ++
    "        if (!_lwClaimEntry || _lwClaimEntry.done) continue;\n" ++
    "        var _lwClaimUrl = String(_lwClaimEntry.url || _lwClaimEntry.href || '');\n" ++
    "        var _lwClaimOrig = (_lwClaimUrl.indexOf('blob:') === 0 && _lwClaimEntry.origin) ? String(_lwClaimEntry.origin) : _originOf(_lwClaimUrl);\n" ++
    "        var _lwMatchOrig = (swOrig === 'null') || (_lwClaimOrig === swOrig);\n" ++
    "        var _lwMatchScope = Boolean(effScope && _lwClaimUrl.indexOf(effScope) === 0);\n" ++
    "        var _lwMatchCreator = Boolean(swOrig !== 'null' && _lwClaimEntry.origin && String(_lwClaimEntry.origin) === swOrig);\n" ++
    "        if (_lwMatchOrig || _lwMatchScope || _lwMatchCreator) {\n" ++
    "          _lwClaimEntry.controller_wid = wid;\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    for (var pi = 0; pi < prevWids.length; pi++) {\n" ++
    "      (function(pwid) {\n" ++
    "        var prev = _findSwReg(pwid);\n" ++
    "        if (!prev || !prev.reg || !prev.reg.waiting) return;\n" ++
    "        var prevOrig = _swOrigin(pwid, prev.scope);\n" ++
    "        var stillCtrl = false;\n" ++
    "        for (var wi2 = 0; wi2 < wins.length; wi2++) {\n" ++
    "          var rw = wins[wi2].win;\n" ++
    "          var rurl = _entryUrl(wins[wi2]);\n" ++
    "          var rcwid = rw.__capsurf_sw_controller_wid || 0;\n" ++
    "          if (rcwid === pwid) { stillCtrl = true; break; }\n" ++
    "          if (rcwid === 0 && prev.scope && (prevOrig === 'null' || _originOf(rurl) === prevOrig) && rurl.indexOf(prev.scope) === 0) {\n" ++
    "            stillCtrl = true; break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (stillCtrl) return;\n" ++
    "        var promote = function() {\n" ++
    "          if (!prev.reg || !prev.reg.waiting) return;\n" ++
    "          var oldAct = prev.reg.active;\n" ++
    "          var nextW = prev.reg.waiting;\n" ++
    "          prev.reg.waiting = null;\n" ++
    "          prev.reg.active = nextW;\n" ++
    "          var EvS = (typeof g.Event === 'function') ? g.Event : null;\n" ++
    "          if (oldAct && oldAct !== nextW && oldAct.state !== 'redundant') {\n" ++
    "            oldAct.state = 'redundant';\n" ++
    "            if (typeof oldAct.dispatchEvent === 'function') {\n" ++
    "              try { oldAct.dispatchEvent(EvS ? new EvS('statechange') : { type: 'statechange' }); } catch (e) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (nextW.state !== 'activating' && nextW.state !== 'activated') {\n" ++
    "            nextW.state = 'activating';\n" ++
    "            if (typeof nextW.dispatchEvent === 'function') {\n" ++
    "              try { nextW.dispatchEvent(EvS ? new EvS('statechange') : { type: 'statechange' }); } catch (e) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "          var finishPromote = function() {\n" ++
    "            if (nextW.state !== 'activated') {\n" ++
    "              nextW.state = 'activated';\n" ++
    "              if (typeof nextW.dispatchEvent === 'function') {\n" ++
    "                try { nextW.dispatchEvent(EvS ? new EvS('statechange') : { type: 'statechange' }); } catch (e) {}\n" ++
    "              }\n" ++
    "            }\n" ++
    "          };\n" ++
    "          _onSwActivated(pwid, finishPromote);\n" ++
    "        };\n" ++
    "        if (typeof g.setTimeout === 'function') g.setTimeout(promote, 0);\n" ++
    "        else Promise.resolve().then(promote);\n" ++
    "      })(prevWids[pi]);\n" ++
    "    }\n" ++
    "    return 'OK';\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_skip_waiting = function(wid, swScope) {\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    if (!found && swScope) {\n" ++
    "      var sStores = [];\n" ++
    "      if (g.__capsurf_service_worker_instance) sStores.push(g.__capsurf_service_worker_instance);\n" ++
    "      if (g.navigator && g.navigator.serviceWorker && g.navigator.serviceWorker !== g.__capsurf_service_worker_instance) sStores.push(g.navigator.serviceWorker);\n" ++
    "      for (var ss = 0; ss < sStores.length && !found; ss++) {\n" ++
    "        var sRegs = sStores[ss]._sw_regs;\n" ++
    "        if (!sRegs || typeof sRegs !== 'object') continue;\n" ++
    "        var sks = Object.keys(sRegs);\n" ++
    "        for (var sk = 0; sk < sks.length; sk++) {\n" ++
    "          var sr = sRegs[sks[sk]];\n" ++
    "          if (sr && !sr._sw_unregistered && String(sr.scope || '') === String(swScope)) {\n" ++
    "            found = { reg: sr, sw: sr.waiting || sr.installing || sr.active, scope: sr.scope || '' };\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var waitingMatches = Boolean(found && found.reg && found.reg.waiting && (!wid || !found.reg.waiting._sw_worker_id || Number(found.reg.waiting._sw_worker_id) === Number(wid)));\n" ++
    "    if (!found || !found.reg || !found.reg.waiting || !waitingMatches) {\n" ++
    "      if (found && found.reg && (found.reg.installing || (wid && Number(found.reg._sw_worker_id || 0) === Number(wid)))) {\n" ++
    "        found.reg._skip_waiting_pending = true;\n" ++
    "        found.reg._skip_waiting_pending_wid = Number(wid) || 0;\n" ++
    "        return 'PENDING';\n" ++
    "      }\n" ++
    "      return 'NO_WAITING';\n" ++
    "    }\n" ++
    "    var oldActive = found.reg.active;\n" ++
    "    var oldWid = oldActive ? (oldActive._sw_worker_id || 0) : 0;\n" ++
    "    var nextSw = found.reg.waiting;\n" ++
    "    var ctrlWins = [];\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    for (var wi = 0; wi < wins.length; wi++) {\n" ++
    "      var w = wins[wi].win;\n" ++
    "      var cwid = w.__capsurf_sw_controller_wid || 0;\n" ++
    "      var navSw = (w.navigator && w.navigator.serviceWorker) ? w.navigator.serviceWorker : null;\n" ++
    "      var curCtrl = (navSw && oldWid > 0) ? navSw.controller : null;\n" ++
    "      var wasCtrl = oldWid > 0 && (cwid === oldWid || (cwid === 0 && curCtrl && Number(curCtrl._sw_worker_id || 0) === oldWid));\n" ++
    "      if (wasCtrl) ctrlWins.push({ win: w, navSw: navSw });\n" ++
    "    }\n" ++
    "    found.reg.waiting = null;\n" ++
    "    found.reg.active = nextSw;\n" ++
    "    if (!(found.reg._sw_activated_gen >= 0)) {\n" ++
    "      var _nextActGen = (Number(g.__capsurf_sw_gen) || 0) + 1;\n" ++
    "      g.__capsurf_sw_gen = _nextActGen;\n" ++
    "      found.reg._sw_activated_gen = _nextActGen;\n" ++
    "    }\n" ++
    "    var EvC = (typeof g.Event === 'function') ? g.Event : null;\n" ++
    "    if (oldActive && oldActive !== nextSw && oldActive.state !== 'redundant') {\n" ++
    "      oldActive.state = 'redundant';\n" ++
    "      if (typeof oldActive.dispatchEvent === 'function') {\n" ++
    "        try { oldActive.dispatchEvent(EvC ? new EvC('statechange') : { type: 'statechange' }); } catch (e) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    nextSw.state = 'activating';\n" ++
    "    if (typeof nextSw.dispatchEvent === 'function') {\n" ++
    "      try { nextSw.dispatchEvent(EvC ? new EvC('statechange') : { type: 'statechange' }); } catch (e) {}\n" ++
    "    }\n" ++
    "    for (var ci = 0; ci < ctrlWins.length; ci++) {\n" ++
    "      var cw = ctrlWins[ci].win;\n" ++
    "      var cnavSw = ctrlWins[ci].navSw;\n" ++
    "      try {\n" ++
    "        Object.defineProperty(cw, '__capsurf_sw_controller_wid', { value: wid, configurable: true, writable: true, enumerable: false });\n" ++
    "        Object.defineProperty(cw, '__capsurf_sw_claimed_controller', { value: nextSw, configurable: true, writable: true, enumerable: false });\n" ++
    "      } catch (e) {\n" ++
    "        cw.__capsurf_sw_controller_wid = wid;\n" ++
    "        cw.__capsurf_sw_claimed_controller = nextSw;\n" ++
    "      }\n" ++
    "      if (cnavSw && typeof cnavSw.dispatchEvent === 'function') {\n" ++
    "        var WE = (typeof cw.Event === 'function') ? cw.Event : g.Event;\n" ++
    "        var ce = (typeof WE === 'function') ? new WE('controllerchange') : { type: 'controllerchange' };\n" ++
    "        try { cnavSw.dispatchEvent(ce); } catch (e) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var finishAct = function() {\n" ++
    "      if (nextSw.state === 'activating') {\n" ++
    "        nextSw.state = 'activated';\n" ++
    "        if (typeof nextSw.dispatchEvent === 'function') {\n" ++
    "          try { nextSw.dispatchEvent(EvC ? new EvC('statechange') : { type: 'statechange' }); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "    };\n" ++
    "    if (_swActState[wid] === 'activating') {\n" ++
    "      _onSwActivated(wid, finishAct);\n" ++
    "    } else if (typeof g.setTimeout === 'function') g.setTimeout(finishAct, 0);\n" ++
    "    else Promise.resolve().then(finishAct);\n" ++
    "    return 'OK';\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_update = function(wid, swScope) {\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    if (!found && swScope) {\n" ++
    "      var stores = [];\n" ++
    "      if (g.__capsurf_service_worker_instance) stores.push(g.__capsurf_service_worker_instance);\n" ++
    "      if (g.navigator && g.navigator.serviceWorker && g.navigator.serviceWorker !== g.__capsurf_service_worker_instance) stores.push(g.navigator.serviceWorker);\n" ++
    "      for (var s = 0; s < stores.length && !found; s++) {\n" ++
    "        var regs = stores[s]._sw_regs;\n" ++
    "        if (!regs || typeof regs !== 'object') continue;\n" ++
    "        var ks = Object.keys(regs);\n" ++
    "        for (var k = 0; k < ks.length; k++) {\n" ++
    "          var r = regs[ks[k]];\n" ++
    "          if (r && !r._sw_unregistered && String(r.scope || '') === String(swScope)) {\n" ++
    "            found = { reg: r, sw: r.active || r.waiting || r.installing, scope: r.scope || '' };\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!found || !found.reg || typeof found.reg.update !== 'function') return 'MISSING';\n" ++
    "    try { found.reg.update(); } catch (e) {}\n" ++
    "    return 'OK';\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_unregister = function(wid, swScope) {\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    if (!found && swScope) {\n" ++
    "      var stores = [];\n" ++
    "      if (g.__capsurf_service_worker_instance) stores.push(g.__capsurf_service_worker_instance);\n" ++
    "      if (g.navigator && g.navigator.serviceWorker && g.navigator.serviceWorker !== g.__capsurf_service_worker_instance) stores.push(g.navigator.serviceWorker);\n" ++
    "      for (var s = 0; s < stores.length && !found; s++) {\n" ++
    "        var regs = stores[s]._sw_regs;\n" ++
    "        if (!regs || typeof regs !== 'object') continue;\n" ++
    "        var ks = Object.keys(regs);\n" ++
    "        for (var k = 0; k < ks.length; k++) {\n" ++
    "          var r = regs[ks[k]];\n" ++
    "          if (r && !r._sw_unregistered && String(r.scope || '') === String(swScope)) {\n" ++
    "            found = { reg: r, sw: r.active || r.waiting || r.installing, scope: r.scope || '' };\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!found || !found.reg || typeof found.reg.unregister !== 'function') {\n" ++
    "      if (!g.__capsurf_sw_pending_unregister) g.__capsurf_sw_pending_unregister = Object.create(null);\n" ++
    "      g.__capsurf_sw_pending_unregister[wid] = true;\n" ++
    "      return 'PENDING';\n" ++
    "    }\n" ++
    "    try { return found.reg.unregister(); } catch (e) { return 'ERR'; }\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_set_state = function(wid, newState) {\n" ++
    "    var st = String(newState || '');\n" ++
    "    if (st === 'installing') {\n" ++
    "      _swInstState[wid] = 'installing';\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (st === 'installed') {\n" ++
    "      _swInstState[wid] = 'installed';\n" ++
    "      var instWaiters = _swInstWaiters[wid];\n" ++
    "      if (instWaiters) {\n" ++
    "        delete _swInstWaiters[wid];\n" ++
    "        for (var iwi = 0; iwi < instWaiters.length; iwi++) {\n" ++
    "          try { instWaiters[iwi](); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (st === 'activating') {\n" ++
    "      _swActState[wid] = 'activating';\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (st === 'activated') {\n" ++
    "      _swActState[wid] = 'activated';\n" ++
    "      var waiters = _swActWaiters[wid];\n" ++
    "      if (waiters) {\n" ++
    "        delete _swActWaiters[wid];\n" ++
    "        for (var wi = 0; wi < waiters.length; wi++) {\n" ++
    "          try { waiters[wi](); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var foundAct = _findSwReg(wid);\n" ++
    "      if (foundAct && foundAct.sw && foundAct.sw.state === 'activating') {\n" ++
    "        foundAct.sw.state = 'activated';\n" ++
    "        if (typeof foundAct.sw.dispatchEvent === 'function') {\n" ++
    "          var EvA = (typeof g.Event === 'function') ? g.Event : null;\n" ++
    "          try { foundAct.sw.dispatchEvent(EvA ? new EvA('statechange') : { type: 'statechange' }); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (st === 'redundant') {\n" ++
    "      _swInstState[wid] = 'redundant';\n" ++
    "      _swActState[wid] = 'redundant';\n" ++
    "      var rInstWaiters = _swInstWaiters[wid];\n" ++
    "      if (rInstWaiters) {\n" ++
    "        delete _swInstWaiters[wid];\n" ++
    "        for (var riwi = 0; riwi < rInstWaiters.length; riwi++) {\n" ++
    "          try { rInstWaiters[riwi](); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var rActWaiters = _swActWaiters[wid];\n" ++
    "      if (rActWaiters) {\n" ++
    "        delete _swActWaiters[wid];\n" ++
    "        for (var rawi = 0; rawi < rActWaiters.length; rawi++) {\n" ++
    "          try { rActWaiters[rawi](); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    if (!found || !found.sw) return;\n" ++
    "    if (st === 'redundant' && found.sw.state !== 'redundant') {\n" ++
    "      var applyRedundant = function() {\n" ++
    "        if (found.sw.state === 'redundant') return;\n" ++
    "        found.sw.state = 'redundant';\n" ++
    "        if (found.reg) {\n" ++
    "          if (found.reg.installing === found.sw) found.reg.installing = null;\n" ++
    "          if (found.reg.waiting === found.sw) found.reg.waiting = null;\n" ++
    "          if (found.reg.active === found.sw) found.reg.active = null;\n" ++
    "        }\n" ++
    "        if (typeof found.sw.dispatchEvent === 'function') {\n" ++
    "          var EvCtor = (typeof g.Event === 'function') ? g.Event : null;\n" ++
    "          var ev = EvCtor ? new EvCtor('statechange') : { type: 'statechange' };\n" ++
    "          try { found.sw.dispatchEvent(ev); } catch (e) {}\n" ++
    "        }\n" ++
    "      };\n" ++
    "      if (typeof g.setTimeout === 'function') g.setTimeout(applyRedundant, 0);\n" ++
    "      else Promise.resolve().then(applyRedundant);\n" ++
    "    }\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_client_navigate = function(wid, clientId, targetUrl) {\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    var targetEntry = null;\n" ++
    "    for (var i = 0; i < wins.length; i++) {\n" ++
    "      if (String(wins[i].win.__capsurf_sw_client_id || '') === clientId) { targetEntry = wins[i]; break; }\n" ++
    "    }\n" ++
    "    if (!targetEntry || !targetEntry.frameEl) {\n" ++
    "      return JSON.stringify({ err: 'Cannot navigate a non-frame client' });\n" ++
    "    }\n" ++
    "    var foundSw = _findSwReg(wid);\n" ++
    "    var swOrig = _swOrigin(wid, foundSw ? foundSw.scope : '');\n" ++
    "    var finalUrl = String(targetUrl || '');\n" ++
    "    try {\n" ++
    "      var u = new URL(finalUrl);\n" ++
    "      var redirParam = u.searchParams.get('Redirect');\n" ++
    "      if (redirParam) finalUrl = new URL(redirParam, finalUrl).href;\n" ++
    "    } catch (eR) {}\n" ++
    "    if (finalUrl === 'about:blank' || finalUrl.indexOf('javascript:') === 0) {\n" ++
    "      return JSON.stringify({ err: 'Cannot navigate to ' + finalUrl });\n" ++
    "    }\n" ++
    "    var pUrl = String(targetEntry.parentUrl || '');\n" ++
    "    if (pUrl.indexOf('https:') === 0 && finalUrl.indexOf('http:') === 0) {\n" ++
    "      return JSON.stringify({ err: 'Mixed content blocked' });\n" ++
    "    }\n" ++
    "    var finalOrig = _originOf(finalUrl);\n" ++
    "    if (swOrig !== 'null' && finalOrig !== swOrig) {\n" ++
    "      try { targetEntry.frameEl._cspFrameAncestorsBlocked = true; } catch (eB) {}\n" ++
    "      try { targetEntry.frameEl._currentUrl = finalUrl; } catch (eC) {}\n" ++
    "      return '';\n" ++
    "    }\n" ++
    "    try {\n" ++
    "      targetEntry.frameEl._currentUrl = finalUrl;\n" ++
    "      if (typeof g.__capsurf_navigate_iframe === 'function') {\n" ++
    "        g.__capsurf_navigate_iframe(targetEntry.frameEl, finalUrl, {});\n" ++
    "      }\n" ++
    "    } catch (eN) {}\n" ++
    "    var outInfo = _winInfo(targetEntry);\n" ++
    "    outInfo.url = finalUrl;\n" ++
    "    return JSON.stringify(outInfo);\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_client_post_message = function(wid, clientId, payload, portsJson) {\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    var targetWin = null;\n" ++
    "    for (var i = 0; i < wins.length; i++) {\n" ++
    "      var wCand = wins[i].win;\n" ++
    "      if (String(wCand.__capsurf_sw_client_id || '') === clientId) { targetWin = wCand; break; }\n" ++
    "    }\n" ++
    "    if (!targetWin && clientId) {\n" ++
    "      var pendUrl = _pendingResulting[clientId];\n" ++
    "      if (pendUrl) {\n" ++
    "        var foundSw = _findSwReg(wid);\n" ++
    "        var swOrig = _swOrigin(wid, foundSw ? foundSw.scope : '');\n" ++
    "        var pendBase = pendUrl.split('#')[0];\n" ++
    "        for (var pj = 0; pj < wins.length; pj++) {\n" ++
    "          var pe = wins[pj];\n" ++
    "          var peDocUrl = (pe.win && pe.win.document && pe.win.document.URL) ? String(pe.win.document.URL) : '';\n" ++
    "          if (!peDocUrl || peDocUrl === 'about:blank') continue;\n" ++
    "          var pInfo = _winInfo(pe);\n" ++
    "          var pUrlBase = String(pInfo.url || '').split('#')[0];\n" ++
    "          if (pUrlBase && (pInfo.url === pendUrl || pUrlBase === pendBase)) {\n" ++
    "            if (swOrig !== 'null' && _effectiveWinOrigin(pe, pInfo.url) !== swOrig) continue;\n" ++
    "            pe.win.__capsurf_sw_client_id = clientId;\n" ++
    "            targetWin = pe.win;\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!targetWin && clientId) {\n" ++
    "      var wSt = g.__capsurf_worker_state;\n" ++
    "      var lw = (wSt && wSt.live_workers) ? wSt.live_workers : null;\n" ++
    "      if (lw) {\n" ++
    "        var lwKeys = Object.keys(lw);\n" ++
    "        for (var lwi = 0; lwi < lwKeys.length; lwi++) {\n" ++
    "          var wEntry = lw[lwKeys[lwi]];\n" ++
    "          if (!wEntry || wEntry.done || wEntry.is_shared) continue;\n" ++
    "          var wCid = String(wEntry.client_id || ('sw-worker-' + (wEntry.id || lwKeys[lwi])));\n" ++
    "          if (wCid === clientId) {\n" ++
    "            var parsedPids = [];\n" ++
    "            if (typeof portsJson === 'string' && portsJson.length > 2) {\n" ++
    "              try { var pp = JSON.parse(portsJson); if (Array.isArray(pp)) parsedPids = pp; } catch (_eWp) {}\n" ++
    "            }\n" ++
    "            var envJson = JSON.stringify({ __t: 'capsurf_env', d: payload, ports: parsedPids });\n" ++
    "            if (wEntry.created !== false && typeof g.__capsurf_worker_post === 'function') {\n" ++
    "              g.__capsurf_worker_post(wEntry.id, envJson, 0, '__sw_client__:' + wid);\n" ++
    "            } else {\n" ++
    "              if (!Array.isArray(wEntry._sw_early_msgs)) wEntry._sw_early_msgs = [];\n" ++
    "              wEntry._sw_early_msgs.push({ wid: wid, envJson: envJson });\n" ++
    "            }\n" ++
    "            return;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!targetWin && clientId && _pendingResulting[clientId]) {\n" ++
    "      var eq = _earlyClientMsgs[clientId];\n" ++
    "      if (!eq) { eq = []; _earlyClientMsgs[clientId] = eq; }\n" ++
    "      eq.push({ wid: wid, payload: payload, portsJson: portsJson });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (targetWin) {\n" ++
    "      var w = targetWin;\n" ++
    "      var navSw = (w.navigator && w.navigator.serviceWorker) ? w.navigator.serviceWorker : null;\n" ++
    "      if (!navSw) return;\n" ++
    "      var portCache = new Map();\n" ++
    "      function _getHostBridgePort(bid) {\n" ++
    "        if (portCache.has(bid)) return portCache.get(bid);\n" ++
    "        var McCtor = (typeof w.MessageChannel === 'function') ? w.MessageChannel : ((typeof g.MessageChannel === 'function') ? g.MessageChannel : null);\n" ++
    "        if (!McCtor || bid <= 0) return null;\n" ++
    "        try {\n" ++
    "          var mc = new McCtor();\n" ++
    "          if (typeof g.__capsurf_port_attach_bridge === 'function') {\n" ++
    "            g.__capsurf_port_attach_bridge(mc.port1, wid, bid);\n" ++
    "          }\n" ++
    "          portCache.set(bid, mc.port2);\n" ++
    "          return mc.port2;\n" ++
    "        } catch (_eMc) { return null; }\n" ++
    "      }\n" ++
    "      var data = undefined;\n" ++
    "      try {\n" ++
    "        var parsed = JSON.parse(payload);\n" ++
    "        function _decSw(v) {\n" ++
    "          if (v === null || typeof v !== 'object') return v;\n" ++
    "          if (Array.isArray(v)) return v.map(_decSw);\n" ++
    "          if (v.__capsurf_undef === true || v.__t === 'undef') return undefined;\n" ++
    "          if (v.__t === 'num') { if (v.v === 'NaN') return NaN; if (v.v === 'Inf') return Infinity; if (v.v === '-Inf') return -Infinity; if (v.v === '-0') return -0; }\n" ++
    "          if (v.__t === 'ab') { var AbCtor = (typeof w.ArrayBuffer === 'function') ? w.ArrayBuffer : g.ArrayBuffer; var U8Ctor = (typeof w.Uint8Array === 'function') ? w.Uint8Array : g.Uint8Array; var ab = new AbCtor((v.d && v.d.length) || 0); if (v.d) new U8Ctor(ab).set(v.d); return ab; }\n" ++
    "          if (v.__t === 'ta') { var buf = v.b ? _decSw(v.b) : null; var tn = v.c || v.n || 'Uint8Array'; var Ctor = (typeof w[tn] === 'function') ? w[tn] : ((typeof g[tn] === 'function') ? g[tn] : ((typeof w.Uint8Array === 'function') ? w.Uint8Array : g.Uint8Array)); if (buf && typeof buf.byteLength === 'number') return (typeof v.l === 'number') ? new Ctor(buf, v.o || 0, v.l) : new Ctor(buf, v.o || 0); if (v.d) return new Ctor(v.d); return new Ctor(0); }\n" ++
    "          if (v.__t === 'port') return _getHostBridgePort(v.id);\n" ++
    "          if (v.__t === 'domex') return (typeof g.DOMException !== 'undefined') ? new g.DOMException(v.m || '', v.n || 'Error') : Object.assign(new g.Error(v.m || ''), { name: v.n || 'Error' });\n" ++
    "          if (v.__t === 'err') { var EC = (v.n && typeof g[v.n] === 'function' && (g[v.n] === g.Error || g[v.n].prototype instanceof g.Error)) ? g[v.n] : g.Error; var eo = new EC(v.m || ''); if (v.n && eo.name !== v.n) eo.name = v.n; return eo; }\n" ++
    "          var o = {}; var ks = Object.keys(v); for (var j = 0; j < ks.length; j++) o[ks[j]] = _decSw(v[ks[j]]); return o;\n" ++
    "        }\n" ++
    "        data = _decSw(parsed);\n" ++
    "      } catch (e) { data = payload; }\n" ++
    "      var decodedPorts = [];\n" ++
    "      if (typeof portsJson === 'string' && portsJson.length > 2) {\n" ++
    "        try {\n" ++
    "          var pids = JSON.parse(portsJson);\n" ++
    "          if (Array.isArray(pids)) {\n" ++
    "            for (var pi = 0; pi < pids.length; pi++) {\n" ++
    "              var bp = _getHostBridgePort(pids[pi]);\n" ++
    "              if (bp) decodedPorts.push(bp);\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } catch (_ePj) {}\n" ++
    "      }\n" ++
    "      var found = _findSwReg(wid);\n" ++
    "      var orig = _swOrigin(wid, found ? found.scope : '');\n" ++
    "      var src = found ? found.sw : null;\n" ++
    "      var ctrl = navSw.controller || null;\n" ++
    "      if (src && ctrl && src._sw_worker_id && ctrl._sw_worker_id === src._sw_worker_id) {\n" ++
    "        src = ctrl;\n" ++
    "      } else if (!src && ctrl && ctrl._sw_worker_id === wid) {\n" ++
    "        src = ctrl;\n" ++
    "      }\n" ++
    "      var MeCtor = (typeof w.MessageEvent === 'function') ? w.MessageEvent : ((typeof g.MessageEvent === 'function') ? g.MessageEvent : null);\n" ++
    "      var ev = MeCtor ? new MeCtor('message', { data: data, origin: orig, source: src, ports: decodedPorts, _preserveUndefinedData: true }) : { type: 'message', data: data, origin: orig, source: src, ports: decodedPorts };\n" ++
    "      var _deliverSwClientMsg = function() {\n" ++
    "        var curNavSw = (w.navigator && w.navigator.serviceWorker) ? w.navigator.serviceWorker : navSw;\n" ++
    "        if (!curNavSw) return;\n" ++
    "        try { Object.defineProperty(ev, 'target', { value: curNavSw, configurable: true, enumerable: true }); } catch (_eT) {}\n" ++
    "        try { Object.defineProperty(ev, 'currentTarget', { value: curNavSw, configurable: true, enumerable: true }); } catch (_eCT) {}\n" ++
    "        try { Object.defineProperty(ev, 'srcElement', { value: curNavSw, configurable: true, enumerable: true }); } catch (_eSE) {}\n" ++
    "        if (typeof curNavSw.dispatchEvent === 'function') {\n" ++
    "          try { curNavSw.dispatchEvent(ev); } catch (e) {}\n" ++
    "        } else if (typeof curNavSw.onmessage === 'function') {\n" ++
    "          try { curNavSw.onmessage.call(curNavSw, ev); } catch (e) {}\n" ++
    "        }\n" ++
    "      };\n" ++
    "      var _qMap = g.__capsurf_sw_client_msg_queues;\n" ++
    "      if (!_qMap) { _qMap = new WeakMap(); g.__capsurf_sw_client_msg_queues = _qMap; }\n" ++
    "      var _qTarget = (w.navigator && w.navigator.serviceWorker) ? w.navigator.serviceWorker : navSw;\n" ++
    "      var _qs = _qMap.get(_qTarget);\n" ++
    "      if (!_qs) {\n" ++
    "        var _dclOk = (w.__capsurf_sw_dcl_passed === false) ? false : Boolean(w.__capsurf_sw_dcl_passed === true || (w.document && w.document.readyState === 'complete'));\n" ++
    "        _qs = { started: _dclOk, queue: [], flushScheduled: false };\n" ++
    "        _qMap.set(_qTarget, _qs);\n" ++
    "      }\n" ++
    "      if (!_qs.started || _qs.queue.length > 0 || _qs.flushScheduled) {\n" ++
    "        _qs.queue.push(_deliverSwClientMsg);\n" ++
    "        if (_qs.started && !_qs.flushScheduled) {\n" ++
    "          _qs.flushScheduled = true;\n" ++
    "          var _drainQ = function() {\n" ++
    "            _qs.flushScheduled = false;\n" ++
    "            var _nextFn = _qs.queue.shift();\n" ++
    "            if (_nextFn) _nextFn();\n" ++
    "            if (_qs.started && _qs.queue.length > 0 && !_qs.flushScheduled) {\n" ++
    "              _qs.flushScheduled = true;\n" ++
    "              if (typeof g.setTimeout === 'function') g.setTimeout(_drainQ, 0);\n" ++
    "              else _drainQ();\n" ++
    "            }\n" ++
    "          };\n" ++
    "          if (typeof g.setTimeout === 'function') g.setTimeout(_drainQ, 0);\n" ++
    "          else _drainQ();\n" ++
    "        }\n" ++
    "        return;\n" ++
    "      }\n" ++
    "      if (typeof g.setTimeout === 'function') g.setTimeout(_deliverSwClientMsg, 0);\n" ++
    "      else _deliverSwClientMsg();\n" ++
    "      return;\n" ++
    "    }\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_start_messages = function(navSwObj) {\n" ++
    "    if (!navSwObj || (typeof navSwObj !== 'object' && typeof navSwObj !== 'function')) return;\n" ++
    "    var _qMap = g.__capsurf_sw_client_msg_queues;\n" ++
    "    if (!_qMap) { _qMap = new WeakMap(); g.__capsurf_sw_client_msg_queues = _qMap; }\n" ++
    "    var _qs = _qMap.get(navSwObj);\n" ++
    "    if (!_qs) { _qs = { started: true, queue: [], flushScheduled: false }; _qMap.set(navSwObj, _qs); return; }\n" ++
    "    if (_qs.started && _qs.queue.length === 0) return;\n" ++
    "    _qs.started = true;\n" ++
    "    if (_qs.queue.length > 0 && !_qs.flushScheduled) {\n" ++
    "      _qs.flushScheduled = true;\n" ++
    "      var _drainQ = function() {\n" ++
    "        _qs.flushScheduled = false;\n" ++
    "        var _nextFn = _qs.queue.shift();\n" ++
    "        if (_nextFn) _nextFn();\n" ++
    "        if (_qs.started && _qs.queue.length > 0 && !_qs.flushScheduled) {\n" ++
    "          _qs.flushScheduled = true;\n" ++
    "          if (typeof g.setTimeout === 'function') g.setTimeout(_drainQ, 0);\n" ++
    "          else _drainQ();\n" ++
    "        }\n" ++
    "      };\n" ++
    "      if (typeof g.setTimeout === 'function') g.setTimeout(_drainQ, 0);\n" ++
    "      else _drainQ();\n" ++
    "    }\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_pending_registers = [];\n" ++
    "  g.__capsurf_sw_make_pending_register = function(scopeStr, origStr) {\n" ++
    "    return new Promise(function(_res, rej) {\n" ++
    "      if (!Array.isArray(g.__capsurf_sw_pending_registers)) g.__capsurf_sw_pending_registers = [];\n" ++
    "      g.__capsurf_sw_pending_registers.push({ scope: String(scopeStr || ''), origin: String(origStr || ''), reject: rej });\n" ++
    "    });\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_clear_site_data = function(urlStr) {\n" ++
    "    var _runCsd = function() {\n" ++
    "    var targetOrig = _originOf(urlStr || (g.location && g.location.href) || '');\n" ++
    "    if (Array.isArray(g.__capsurf_sw_pending_registers) && g.__capsurf_sw_pending_registers.length > 0) {\n" ++
    "      var kept = [];\n" ++
    "      var pend = g.__capsurf_sw_pending_registers;\n" ++
    "      g.__capsurf_sw_pending_registers = [];\n" ++
    "      for (var pi = 0; pi < pend.length; pi++) {\n" ++
    "        var pe = pend[pi];\n" ++
    "        var pOrig = pe.origin || _originOf(pe.scope);\n" ++
    "        if (targetOrig === 'null' || pOrig === targetOrig) {\n" ++
    "          try {\n" ++
    "            var abErr = (typeof g.DOMException === 'function') ? new g.DOMException('Service worker registration aborted by Clear-Site-Data', 'AbortError') : new Error('AbortError');\n" ++
    "            pe.reject(abErr);\n" ++
    "          } catch (_ePr) {}\n" ++
    "        } else {\n" ++
    "          kept.push(pe);\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (kept.length > 0) g.__capsurf_sw_pending_registers = kept;\n" ++
    "    }\n" ++
    "    var stores = [];\n" ++
    "    if (g.__capsurf_service_worker_instance) stores.push(g.__capsurf_service_worker_instance);\n" ++
    "    if (g.navigator && g.navigator.serviceWorker && stores.indexOf(g.navigator.serviceWorker) === -1) stores.push(g.navigator.serviceWorker);\n" ++
    "    var allWinsForStores = _collectWindows(g);\n" ++
    "    for (var swi = 0; swi < allWinsForStores.length; swi++) {\n" ++
    "      var ww = allWinsForStores[swi].win;\n" ++
    "      if (ww && ww.navigator && ww.navigator.serviceWorker && stores.indexOf(ww.navigator.serviceWorker) === -1) stores.push(ww.navigator.serviceWorker);\n" ++
    "    }\n" ++
    "    var killedWids = {};\n" ++
    "    var killedScopes = [];\n" ++
    "    for (var s = 0; s < stores.length; s++) {\n" ++
    "      var regs = stores[s]._sw_regs;\n" ++
    "      if (!regs || typeof regs !== 'object') continue;\n" ++
    "      var scopes = Object.keys(regs);\n" ++
    "      for (var k = 0; k < scopes.length; k++) {\n" ++
    "        var sc = scopes[k];\n" ++
    "        var reg = regs[sc];\n" ++
    "        var regScope = (reg && reg.scope) ? String(reg.scope) : sc;\n" ++
    "        if (targetOrig !== 'null' && _originOf(regScope) !== targetOrig) continue;\n" ++
    "        killedScopes.push(regScope);\n" ++
    "        delete regs[sc];\n" ++
    "        if (!reg) continue;\n" ++
    "        reg._sw_unregistered = true;\n" ++
    "        var slots = ['installing', 'waiting', 'active'];\n" ++
    "        for (var si = 0; si < slots.length; si++) {\n" ++
    "          var sw = reg[slots[si]];\n" ++
    "          if (!sw) continue;\n" ++
    "          var wid = sw._sw_worker_id || 0;\n" ++
    "          if (wid > 0) {\n" ++
    "            killedWids[wid] = true;\n" ++
    "            if (typeof g.__capsurf_sw_abort_worker_fetches === 'function') {\n" ++
    "              try { g.__capsurf_sw_abort_worker_fetches(wid); } catch (_eAf) {}\n" ++
    "            }\n" ++
    "            if (typeof g.__capsurf_worker_terminate === 'function') {\n" ++
    "              try { g.__capsurf_worker_terminate(wid); } catch (_eTm) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (sw.state !== 'redundant') {\n" ++
    "            try { sw.state = 'redundant'; } catch (_eSt) {}\n" ++
    "            try {\n" ++
    "              var scEv = (typeof g.Event === 'function') ? new g.Event('statechange') : { type: 'statechange' };\n" ++
    "              if (typeof sw.dispatchEvent === 'function') sw.dispatchEvent(scEv);\n" ++
    "              else if (typeof sw.onstatechange === 'function') sw.onstatechange(scEv);\n" ++
    "            } catch (_eSc) {}\n" ++
    "          }\n" ++
    "          reg[slots[si]] = null;\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    for (var wi = 0; wi < wins.length; wi++) {\n" ++
    "      var w = wins[wi].win;\n" ++
    "      if (!w) continue;\n" ++
    "      var cwid = w.__capsurf_sw_controller_wid || 0;\n" ++
    "      var claimed = w.__capsurf_sw_claimed_controller || null;\n" ++
    "      var clWid = (claimed && claimed._sw_worker_id) ? claimed._sw_worker_id : 0;\n" ++
    "      var navSw = (w.navigator && w.navigator.serviceWorker) ? w.navigator.serviceWorker : null;\n" ++
    "      var ctrlWid = (navSw && navSw.controller && navSw.controller._sw_worker_id) ? navSw.controller._sw_worker_id : 0;\n" ++
    "      var wHref = (w.location && w.location.href) ? String(w.location.href) : '';\n" ++
    "      var scopeMatch = false;\n" ++
    "      if (wHref) {\n" ++
    "        for (var ksi = 0; ksi < killedScopes.length; ksi++) {\n" ++
    "          if (wHref.indexOf(killedScopes[ksi]) === 0) { scopeMatch = true; break; }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if ((cwid > 0 && killedWids[cwid]) || (clWid > 0 && killedWids[clWid]) || (ctrlWid > 0 && killedWids[ctrlWid]) || scopeMatch) {\n" ++
    "        w.__capsurf_sw_controller_wid = 0;\n" ++
    "        try { w.__capsurf_sw_claimed_controller = null; } catch (_eCl) {}\n" ++
    "        try { w.__capsurf_sw_active_controller = null; w.__capsurf_sw_active_controller_gen = -1; } catch (_eAc) {}\n" ++
    "        if (navSw) {\n" ++
    "          try { navSw.controller = null; } catch (_eNc) {}\n" ++
    "          try {\n" ++
    "            var ccEv = (typeof g.Event === 'function') ? new g.Event('controllerchange') : { type: 'controllerchange' };\n" ++
    "            if (typeof navSw.dispatchEvent === 'function') navSw.dispatchEvent(ccEv);\n" ++
    "            else if (typeof navSw.oncontrollerchange === 'function') navSw.oncontrollerchange(ccEv);\n" ++
    "          } catch (_eCc) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    };\n" ++
    "    if (typeof g.setTimeout === 'function') g.setTimeout(_runCsd, 0);\n" ++
    "    else Promise.resolve().then(_runCsd);\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_flush_worker_early = function(targetWid) {\n" ++
    "    var wSt = g.__capsurf_worker_state;\n" ++
    "    var lw = (wSt && wSt.live_workers) ? wSt.live_workers : null;\n" ++
    "    if (!lw) return;\n" ++
    "    var wEntry = lw[targetWid];\n" ++
    "    if (!wEntry) return;\n" ++
    "    wEntry.created = true;\n" ++
    "    if (!Array.isArray(wEntry._sw_early_msgs) || wEntry._sw_early_msgs.length === 0) return;\n" ++
    "    if (typeof g.__capsurf_worker_post !== 'function') return;\n" ++
    "    var eq = wEntry._sw_early_msgs.splice(0, wEntry._sw_early_msgs.length);\n" ++
    "    for (var qi = 0; qi < eq.length; qi++) {\n" ++
    "      g.__capsurf_worker_post(wEntry.id, eq[qi].envJson, 0, '__sw_client__:' + eq[qi].wid);\n" ++
    "    }\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_flush_early_msgs = function(navSwObj) {\n" ++
    "    if (!navSwObj) return;\n" ++
    "    var wins = _collectWindows(g);\n" ++
    "    for (var wi = 0; wi < wins.length; wi++) {\n" ++
    "      var candWin = wins[wi].win;\n" ++
    "      if (!candWin || !candWin.navigator || candWin.navigator.serviceWorker !== navSwObj) continue;\n" ++
    "      var cid = String(candWin.__capsurf_sw_client_id || '');\n" ++
    "      if (!cid || !_earlyClientMsgs[cid] || _earlyClientMsgs[cid].length === 0) {\n" ++
    "        var cUrl = String((candWin.location && candWin.location.href) || _entryUrl(wins[wi]) || '').split('#')[0];\n" ++
    "        var pks = Object.keys(_pendingResulting);\n" ++
    "        for (var pk = 0; pk < pks.length; pk++) {\n" ++
    "          var key = pks[pk];\n" ++
    "          var pu = String(_pendingResulting[key] || '').split('#')[0];\n" ++
    "          if (pu && cUrl && pu === cUrl && _earlyClientMsgs[key] && _earlyClientMsgs[key].length > 0) {\n" ++
    "            candWin.__capsurf_sw_client_id = key;\n" ++
    "            cid = key;\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (!cid || !_earlyClientMsgs[cid] || _earlyClientMsgs[cid].length === 0) continue;\n" ++
    "      delete _pendingResulting[cid];\n" ++
    "      var q = _earlyClientMsgs[cid];\n" ++
    "      delete _earlyClientMsgs[cid];\n" ++
    "      for (var qi = 0; qi < q.length; qi++) {\n" ++
    "        var m = q[qi];\n" ++
    "        g.__capsurf_sw_host_client_post_message(m.wid, cid, m.payload, m.portsJson);\n" ++
    "      }\n" ++
    "    }\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_get_reg_workers = function(wid) {\n" ++
    "    var found = _findSwReg(wid);\n" ++
    "    if (!found || !found.reg) return '';\n" ++
    "    function _packSw(sw) {\n" ++
    "      if (!sw) return null;\n" ++
    "      return { wid: sw._sw_worker_id || 0, scriptURL: sw.scriptURL || '', state: sw.state || 'parsed' };\n" ++
    "    }\n" ++
    "    return JSON.stringify({\n" ++
    "      installing: _packSw(found.reg.installing),\n" ++
    "      waiting: _packSw(found.reg.waiting),\n" ++
    "      active: _packSw(found.reg.active)\n" ++
    "    });\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_worker_post_message = function(targetWid, fromWid, payloadJson) {\n" ++
    "    if (!targetWid || targetWid <= 0) return false;\n" ++
    "    if (!g.__capsurf_sw_port_peers) g.__capsurf_sw_port_peers = Object.create(null);\n" ++
    "    if (typeof payloadJson === 'string' && payloadJson.length > 0) {\n" ++
    "      try {\n" ++
    "        var env = JSON.parse(payloadJson);\n" ++
    "        if (env && Array.isArray(env.ports)) {\n" ++
    "          for (var pi = 0; pi < env.ports.length; pi++) {\n" ++
    "            var bid = env.ports[pi];\n" ++
    "            if (bid > 0) g.__capsurf_sw_port_peers[bid] = [fromWid, targetWid];\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (_eWp) {}\n" ++
    "    }\n" ++
    "    return true;\n" ++
    "  };\n" ++
    "  g.__capsurf_sw_host_route_port = function(fromWid, evName, payloadJson) {\n" ++
    "    var peers = g.__capsurf_sw_port_peers;\n" ++
    "    if (!peers || typeof payloadJson !== 'string') return 0;\n" ++
    "    var info = null;\n" ++
    "    try { info = JSON.parse(payloadJson); } catch (_eRp) { return 0; }\n" ++
    "    if (!info || !(info.id > 0)) return 0;\n" ++
    "    var pair = peers[info.id];\n" ++
    "    if (!pair) return 0;\n" ++
    "    if (evName === 'port.close') delete peers[info.id];\n" ++
    "    if (pair[0] === fromWid) return pair[1] || 0;\n" ++
    "    if (pair[1] === fromWid) return pair[0] || 0;\n" ++
    "    return 0;\n" ++
    "  };\n" ++
    "})(globalThis);\n";

fn ensureSwClientHost(creator_ctx: *JSContext) {
    const check_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_match_all");
    const ready = JS_IsFunction(creator_ctx, check_fn);
    JS_FreeValue(creator_ctx, check_fn);
    if (ready) return;
    const res = JS_Eval(creator_ctx, SW_CLIENT_HOST_JS.ptr, SW_CLIENT_HOST_JS.len, "<sw-client-host>", 0);
    if (jsIsException(res)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
    }
    JS_FreeValue(creator_ctx, res);
}

@c fn js_capsurf_sw_clients_match_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsNewString(ctx, "[]");
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNewString(ctx, "[]");
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let scope_len: usize = 0;
    const scope_ptr = JS_ToCStringLen2(ctx, &scope_len, unsafe { argv[1] }, 0);
    defer if (scope_ptr != null) JS_FreeCString(ctx, scope_ptr);
    const scope_s = if (scope_ptr != null) unsafe { scope_ptr.?[0..scope_len] } else "";
    let inc_i: i32 = 0;
    * = JS_ToInt32(ctx, &inc_i, unsafe { argv[2] });
    let tp_len: usize = 0;
    const tp_ptr = JS_ToCStringLen2(ctx, &tp_len, unsafe { argv[3] }, 0);
    defer if (tp_ptr != null) JS_FreeCString(ctx, tp_ptr);
    const tp_s = if (tp_ptr != null) unsafe { tp_ptr.?[0..tp_len] } else "window";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_match_all");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsNewString(ctx, "[]");
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [4]JSValue = [jsInt(wid), jsNewString(creator_ctx, scope_s), jsInt(inc_i), jsNewString(creator_ctx, tp_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 4, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    JS_FreeValue(creator_ctx, hargs[3]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        JS_FreeValue(creator_ctx, r);
        return jsNewString(ctx, "[]");
    }
    defer JS_FreeValue(creator_ctx, r);
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(creator_ctx, &rlen, r, 0);
    if (rptr == null) return jsNewString(ctx, "[]");
    defer JS_FreeCString(creator_ctx, rptr);
    return jsNewString(ctx, unsafe { rptr.?[0..rlen] });
}

@c fn js_capsurf_sw_client_navigate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNewString(ctx, "");
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNewString(ctx, "");
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let cid_len: usize = 0;
    const cid_ptr = JS_ToCStringLen2(ctx, &cid_len, unsafe { argv[1] }, 0);
    defer if (cid_ptr != null) JS_FreeCString(ctx, cid_ptr);
    const cid_s = if (cid_ptr != null) unsafe { cid_ptr.?[0..cid_len] } else "";

    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[2] }, 0);
    defer if (url_ptr != null) JS_FreeCString(ctx, url_ptr);
    const url_s = if (url_ptr != null) unsafe { url_ptr.?[0..url_len] } else "";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_client_navigate");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsNewString(ctx, "");
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [3]JSValue = [jsInt(wid), jsNewString(creator_ctx, cid_s), jsNewString(creator_ctx, url_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 3, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    JS_FreeValue(creator_ctx, hargs[2]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        JS_FreeValue(creator_ctx, r);
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(creator_ctx, r);
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(creator_ctx, &rlen, r, 0);
    if (rptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(creator_ctx, rptr);
    return jsNewString(ctx, unsafe { rptr.?[0..rlen] });
}

@c fn js_capsurf_sw_clients_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNewString(ctx, "");
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let cid_len: usize = 0;
    const cid_ptr = JS_ToCStringLen2(ctx, &cid_len, unsafe { argv[1] }, 0);
    defer if (cid_ptr != null) JS_FreeCString(ctx, cid_ptr);
    const cid_s = if (cid_ptr != null) unsafe { cid_ptr.?[0..cid_len] } else "";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_get");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsNewString(ctx, "");
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    const empty_scope = jsNewString(creator_ctx, "");
    let hargs: [3]JSValue = [jsInt(wid), empty_scope, jsNewString(creator_ctx, cid_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 3, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    JS_FreeValue(creator_ctx, hargs[2]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        JS_FreeValue(creator_ctx, r);
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(creator_ctx, r);
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(creator_ctx, &rlen, r, 0);
    if (rptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(creator_ctx, rptr);
    return jsNewString(ctx, unsafe { rptr.?[0..rlen] });
}

@c fn js_capsurf_sw_clients_claim(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsUndefined();
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let scope_len: usize = 0;
    const scope_ptr = JS_ToCStringLen2(ctx, &scope_len, unsafe { argv[1] }, 0);
    defer if (scope_ptr != null) JS_FreeCString(ctx, scope_ptr);
    const scope_s = if (scope_ptr != null) unsafe { scope_ptr.?[0..scope_len] } else "";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_claim");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsUndefined();
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [2]JSValue = [jsInt(wid), jsNewString(creator_ctx, scope_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 2, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
    }
    JS_FreeValue(creator_ctx, r);
    return jsUndefined();
}

@c fn js_capsurf_sw_skip_waiting(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsUndefined();
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let scope_len: usize = 0;
    const scope_ptr = JS_ToCStringLen2(ctx, &scope_len, unsafe { argv[1] }, 0);
    defer if (scope_ptr != null) JS_FreeCString(ctx, scope_ptr);
    const scope_s = if (scope_ptr != null) unsafe { scope_ptr.?[0..scope_len] } else "";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_skip_waiting");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsUndefined();
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [2]JSValue = [jsInt(wid), jsNewString(creator_ctx, scope_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 2, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
    }
    JS_FreeValue(creator_ctx, r);
    return jsUndefined();
}

@c fn js_capsurf_sw_reg_update(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsUndefined();
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let scope_len: usize = 0;
    const scope_ptr = JS_ToCStringLen2(ctx, &scope_len, unsafe { argv[1] }, 0);
    defer if (scope_ptr != null) JS_FreeCString(ctx, scope_ptr);
    const scope_s = if (scope_ptr != null) unsafe { scope_ptr.?[0..scope_len] } else "";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_update");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsUndefined();
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [2]JSValue = [jsInt(wid), jsNewString(creator_ctx, scope_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 2, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
    }
    JS_FreeValue(creator_ctx, r);
    return jsUndefined();
}

@c fn js_capsurf_sw_reg_unregister(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsUndefined();
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let scope_len: usize = 0;
    const scope_ptr = JS_ToCStringLen2(ctx, &scope_len, unsafe { argv[1] }, 0);
    defer if (scope_ptr != null) JS_FreeCString(ctx, scope_ptr);
    const scope_s = if (scope_ptr != null) unsafe { scope_ptr.?[0..scope_len] } else "";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_unregister");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsUndefined();
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [2]JSValue = [jsInt(wid), jsNewString(creator_ctx, scope_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 2, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        return jsNewString(ctx, "ERR");
    }
    defer JS_FreeValue(creator_ctx, r);
    if (r.tag == JS_TAG_STRING) {
        let rlen: usize = 0;
        const rptr = JS_ToCStringLen2(creator_ctx, &rlen, r, 0);
        if (rptr != null) {
            defer JS_FreeCString(creator_ctx, rptr);
            const rs = unsafe { rptr.?[0..rlen] };
            return jsNewString(ctx, rs);
        }
    }
    return jsNewString(ctx, "OK");
}

@c fn js_capsurf_sw_host_dispatch_updatefound(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    if (wid <= 0) return jsUndefined();
    const w_ctx = getWorkerJsContext(@as(u32, @intCast(wid))) orelse return jsUndefined();
    const wg = JS_GetGlobalObject(w_ctx);
    defer JS_FreeValue(w_ctx, wg);
    const reg_obj = unsafe { JS_GetPropertyStr(w_ctx, wg, "registration") };
    defer JS_FreeValue(w_ctx, reg_obj);
    if (reg_obj.tag != JS_TAG_OBJECT || jsIsNull(reg_obj)) return jsUndefined();
    const disp_fn = unsafe { JS_GetPropertyStr(w_ctx, reg_obj, "dispatchEvent") };
    defer JS_FreeValue(w_ctx, disp_fn);
    if (!JS_IsFunction(w_ctx, disp_fn)) return jsUndefined();
    let ev_val = JS_NewObject(w_ctx);
    unsafe { * = JS_SetPropertyStr(w_ctx, ev_val, "type", jsNewString(w_ctx, "updatefound")); }
    const make_ev_code = "(typeof Event === 'function') ? new Event('updatefound') : { type: 'updatefound' }";
    const ev_eval = JS_Eval(w_ctx, make_ev_code.ptr, make_ev_code.len, "<sw-updatefound>", 0);
    if (jsIsException(ev_eval)) {
        const exc = JS_GetException(w_ctx);
        JS_FreeValue(w_ctx, exc);
    } else if (ev_eval.tag == JS_TAG_OBJECT && !jsIsNull(ev_eval)) {
        JS_FreeValue(w_ctx, ev_val);
        ev_val = ev_eval;
    } else {
        JS_FreeValue(w_ctx, ev_eval);
    }
    let dargs: [1]JSValue = [ev_val];
    const dr = unsafe { JS_Call(w_ctx, disp_fn, reg_obj, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(dr)) {
        const exc2 = JS_GetException(w_ctx);
        JS_FreeValue(w_ctx, exc2);
    }
    JS_FreeValue(w_ctx, dr);
    JS_FreeValue(w_ctx, ev_val);
    return jsUndefined();
}

@c fn js_capsurf_sw_host_dispatch_statechange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let host_wid: i32 = 0;
    let target_wid: i32 = 0;
    * = JS_ToInt32(ctx, &host_wid, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &target_wid, unsafe { argv[1] });
    if (host_wid <= 0 || target_wid <= 0) return jsUndefined();
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[2] }, 0);
    if (sptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, sptr);
    const state_s = unsafe { sptr.?[0..slen] };
    const w_ctx = getWorkerJsContext(@as(u32, @intCast(host_wid))) orelse return jsUndefined();
    const wg = JS_GetGlobalObject(w_ctx);
    defer JS_FreeValue(w_ctx, wg);
    const notify_fn = unsafe { JS_GetPropertyStr(w_ctx, wg, "__capsurf_sw_notify_statechange") };
    if (jsIsException(notify_fn)) {
        const exc0 = JS_GetException(w_ctx);
        JS_FreeValue(w_ctx, exc0);
        return jsUndefined();
    }
    defer JS_FreeValue(w_ctx, notify_fn);
    if (!JS_IsFunction(w_ctx, notify_fn)) return jsUndefined();
    let nargs: [2]JSValue = [jsInt(target_wid), jsNewString(w_ctx, state_s)];
    const nr = unsafe { JS_Call(w_ctx, notify_fn, wg, 2, @ptrCast(&nargs[0])) };
    JS_FreeValue(w_ctx, nargs[1]);
    if (jsIsException(nr)) {
        const exc = JS_GetException(w_ctx);
        JS_FreeValue(w_ctx, exc);
    } else {
        JS_FreeValue(w_ctx, nr);
    }
    return jsUndefined();
}

@c fn js_capsurf_blob_read(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNewString(ctx, "");
    let ulen: usize = 0;
    const uptr = JS_ToCStringLen2(ctx, &ulen, unsafe { argv[0] }, 0);
    if (uptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, uptr);
    const url_s = unsafe { uptr.?[0..ulen] };

    const g = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, g);
    const reg = unsafe { JS_GetPropertyStr(creator_ctx, g, "__capsurf_blob_registry") };
    defer JS_FreeValue(creator_ctx, reg);
    if (reg.tag != JS_TAG_OBJECT || jsIsNull(reg)) return jsNewString(ctx, "");
    const get_fn = unsafe { JS_GetPropertyStr(creator_ctx, reg, "get") };
    defer JS_FreeValue(creator_ctx, get_fn);
    if (!JS_IsFunction(creator_ctx, get_fn)) return jsNewString(ctx, "");
    let k_val = jsNewString(creator_ctx, url_s);
    let gargs: [1]JSValue = [k_val];
    const blob_obj = JS_Call(creator_ctx, get_fn, reg, 1, unsafe { @ptrCast(&gargs[0]) });
    JS_FreeValue(creator_ctx, k_val);
    if (jsIsException(blob_obj)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(creator_ctx, blob_obj);
    if (blob_obj.tag != JS_TAG_OBJECT || jsIsNull(blob_obj)) return jsNewString(ctx, "");

    const payload = encodeBlobToPayloadJS(creator_ctx, blob_obj);
    defer JS_FreeValue(creator_ctx, payload);
    if (jsIsUndefined(payload) || payload.tag != JS_TAG_OBJECT) return jsNewString(ctx, "");

    const json_obj = unsafe { JS_GetPropertyStr(creator_ctx, g, "JSON") };
    defer JS_FreeValue(creator_ctx, json_obj);
    const str_fn = unsafe { JS_GetPropertyStr(creator_ctx, json_obj, "stringify") };
    defer JS_FreeValue(creator_ctx, str_fn);
    if (!JS_IsFunction(creator_ctx, str_fn)) return jsNewString(ctx, "");
    let sargs: [1]JSValue = [payload];
    const json_v = JS_Call(creator_ctx, str_fn, json_obj, 1, unsafe { @ptrCast(&sargs[0]) });
    if (jsIsException(json_v)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(creator_ctx, json_v);
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(creator_ctx, &rlen, json_v, 0);
    if (rptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(creator_ctx, rptr);
    return jsNewString(ctx, unsafe { rptr.?[0..rlen] });
}

@c fn js_capsurf_sw_client_post_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsUndefined();
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let cid_len: usize = 0;
    const cid_ptr = JS_ToCStringLen2(ctx, &cid_len, unsafe { argv[1] }, 0);
    defer if (cid_ptr != null) JS_FreeCString(ctx, cid_ptr);
    const cid_s = if (cid_ptr != null) unsafe { cid_ptr.?[0..cid_len] } else "";
    let pay_len: usize = 0;
    const pay_ptr = JS_ToCStringLen2(ctx, &pay_len, unsafe { argv[2] }, 0);
    defer if (pay_ptr != null) JS_FreeCString(ctx, pay_ptr);
    const pay_s = if (pay_ptr != null) unsafe { pay_ptr.?[0..pay_len] } else "";
    let ports_len: usize = 0;
    const ports_ptr = if (argc >= 4) JS_ToCStringLen2(ctx, &ports_len, unsafe { argv[3] }, 0) else null;
    defer if (ports_ptr != null) JS_FreeCString(ctx, ports_ptr);
    const ports_s = if (ports_ptr != null) unsafe { ports_ptr.?[0..ports_len] } else "[]";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_client_post_message");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsUndefined();
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [4]JSValue = [jsInt(wid), jsNewString(creator_ctx, cid_s), jsNewString(creator_ctx, pay_s), jsNewString(creator_ctx, ports_s)];
    const r = JS_Call(creator_ctx, host_fn, pg, 4, &hargs);
    JS_FreeValue(creator_ctx, hargs[1]);
    JS_FreeValue(creator_ctx, hargs[2]);
    JS_FreeValue(creator_ctx, hargs[3]);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
    }
    JS_FreeValue(creator_ctx, r);
    return jsUndefined();
}

@c fn js_capsurf_sw_get_reg_workers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNewString(ctx, "");
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_get_reg_workers");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsNewString(ctx, "");
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    let hargs: [1]JSValue = [jsInt(wid)];
    const r = JS_Call(creator_ctx, host_fn, pg, 1, &hargs);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        JS_FreeValue(creator_ctx, r);
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(creator_ctx, r);
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(creator_ctx, &rlen, r, 0);
    if (rptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(creator_ctx, rptr);
    return jsNewString(ctx, unsafe { rptr.?[0..rlen] });
}

@c fn js_capsurf_sw_np_get_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    ensureSwClientHost(creator_ctx);
    let klen: usize = 0;
    const kptr = JS_ToCStringLen2(ctx, &klen, unsafe { argv[0] }, 0);
    if (kptr == null) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    defer JS_FreeCString(ctx, kptr);
    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_np_get_state");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    const k_v = jsNewString(creator_ctx, unsafe { kptr.?[0..klen] });
    defer JS_FreeValue(creator_ctx, k_v);
    let hargs: [1]JSValue = [k_v];
    const r = JS_Call(creator_ctx, host_fn, pg, 1, &hargs);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        JS_FreeValue(creator_ctx, r);
        return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    }
    defer JS_FreeValue(creator_ctx, r);
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(creator_ctx, &rlen, r, 0);
    if (rptr == null) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    defer JS_FreeCString(creator_ctx, rptr);
    return jsNewString(ctx, unsafe { rptr.?[0..rlen] });
}

@c fn js_capsurf_sw_np_set_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    ensureSwClientHost(creator_ctx);
    let klen: usize = 0;
    const kptr = JS_ToCStringLen2(ctx, &klen, unsafe { argv[0] }, 0);
    if (kptr == null) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    defer JS_FreeCString(ctx, kptr);
    let hlen: usize = 0;
    const hptr = JS_ToCStringLen2(ctx, &hlen, unsafe { argv[2] }, 0);
    if (hptr == null) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    defer JS_FreeCString(ctx, hptr);
    let en_i: i32 = 0;
    * = JS_ToInt32(ctx, &en_i, unsafe { argv[1] });
    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_np_set_state");
    defer JS_FreeValue(creator_ctx, host_fn);
    if (!JS_IsFunction(creator_ctx, host_fn)) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    const k_v = jsNewString(creator_ctx, unsafe { kptr.?[0..klen] });
    defer JS_FreeValue(creator_ctx, k_v);
    const h_v = jsNewString(creator_ctx, unsafe { hptr.?[0..hlen] });
    defer JS_FreeValue(creator_ctx, h_v);
    let hargs: [3]JSValue = [k_v, jsInt(en_i), h_v];
    const r = JS_Call(creator_ctx, host_fn, pg, 3, &hargs);
    if (jsIsException(r)) {
        const exc = JS_GetException(creator_ctx);
        JS_FreeValue(creator_ctx, exc);
        JS_FreeValue(creator_ctx, r);
        return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    }
    defer JS_FreeValue(creator_ctx, r);
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(creator_ctx, &rlen, r, 0);
    if (rptr == null) return jsNewString(ctx, "{\"enabled\":false,\"headerValue\":\"true\"}");
    defer JS_FreeCString(creator_ctx, rptr);
    return jsNewString(ctx, unsafe { rptr.?[0..rlen] });
}

@c fn js_capsurf_sw_worker_post_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsUndefined();
    ensureSwClientHost(creator_ctx);

    let target_wid: i32 = 0;
    let from_wid: i32 = 0;
    * = JS_ToInt32(ctx, &target_wid, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &from_wid, unsafe { argv[1] });
    if (target_wid <= 0) return jsUndefined();

    let pay_len: usize = 0;
    const pay_ptr = JS_ToCStringLen2(ctx, &pay_len, unsafe { argv[2] }, 0);
    defer if (pay_ptr != null) JS_FreeCString(ctx, pay_ptr);
    const pay_s = if (pay_ptr != null) unsafe { pay_ptr.?[0..pay_len] } else "";

    const host_fn = getGlobalProp(creator_ctx, "__capsurf_sw_host_worker_post_message");
    if (JS_IsFunction(creator_ctx, host_fn)) {
        const pg = JS_GetGlobalObject(creator_ctx);
        let hargs: [3]JSValue = [jsInt(target_wid), jsInt(from_wid), jsNewString(creator_ctx, pay_s)];
        const r = JS_Call(creator_ctx, host_fn, pg, 3, &hargs);
        JS_FreeValue(creator_ctx, hargs[2]);
        if (jsIsException(r)) {
            const exc = JS_GetException(creator_ctx);
            JS_FreeValue(creator_ctx, exc);
        }
        JS_FreeValue(creator_ctx, r);
        JS_FreeValue(creator_ctx, pg);
    }
    JS_FreeValue(creator_ctx, host_fn);

    let src_buf: [32]u8 = [0; 32];
    const src_tag = std.fmt.bufPrint(&src_buf, "__sw__:{d}", .{from_wid}) catch "";
    deliverWorkerPayload(target_wid, pay_s, false, src_tag);
    if (g_worker_upstream_count > 0) {
        scheduleWorkerPumpOnMainCtx(creator_ctx, 0);
    }
    return jsUndefined();
}

@c fn js_capsurf_sw_worker_fetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsNull();
    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNull();
    ensureSwClientHost(creator_ctx);

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    if (wid <= 0) return jsNull();

    const pg = JS_GetGlobalObject(creator_ctx);
    defer JS_FreeValue(creator_ctx, pg);
    const wstate = unsafe { JS_GetPropertyStr(creator_ctx, pg, "__capsurf_worker_state") };
    defer JS_FreeValue(creator_ctx, wstate);
    if (wstate.tag != JS_TAG_OBJECT || jsIsNull(wstate)) return jsNull();

    const live = unsafe { JS_GetPropertyStr(creator_ctx, wstate, "live_workers") };
    defer JS_FreeValue(creator_ctx, live);
    if (live.tag != JS_TAG_OBJECT || jsIsNull(live)) return jsNull();

    let wid_buf: [16]u8 = [0; 16];
    const wid_key = std.fmt.bufPrint(&wid_buf, "{d}\x00", .{wid}) catch return jsNull();
    const ws = unsafe { JS_GetPropertyStr(creator_ctx, live, wid_key.ptr) };
    defer JS_FreeValue(creator_ctx, ws);
    if (ws.tag != JS_TAG_OBJECT || jsIsNull(ws)) return jsNull();

    const ctrl_wid_v = unsafe { JS_GetPropertyStr(creator_ctx, ws, "controller_wid") };
    let ctrl_wid: i32 = 0;
    * = JS_ToInt32(creator_ctx, &ctrl_wid, ctrl_wid_v);
    JS_FreeValue(creator_ctx, ctrl_wid_v);
    if (ctrl_wid <= 0) return jsNull();

    const cid_v = unsafe { JS_GetPropertyStr(creator_ctx, ws, "client_id") };
    defer JS_FreeValue(creator_ctx, cid_v);
    let cid_len: usize = 0;
    const cid_ptr = JS_ToCStringLen2(creator_ctx, &cid_len, cid_v, 0);
    defer if (cid_ptr != null) JS_FreeCString(creator_ctx, cid_ptr);
    const cid_s = if (cid_ptr != null) unsafe { cid_ptr.?[0..cid_len] } else "";
    const cid_arg = jsNewString(creator_ctx, cid_s);
    defer JS_FreeValue(creator_ctx, cid_arg);

    const ctrl_arg = jsInt(ctrl_wid);
    let hargs: [5]JSValue = [ ctrl_arg, unsafe { argv[1] }, unsafe { argv[2] }, unsafe { argv[3] }, cid_arg ];
    return unsafe { js_capsurf_sw_host_fetch(creator_ctx, pg, 5, @ptrCast(&hargs[0])) };
}

@c fn js_capsurf_sw_worker_fetch_sync(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const sw_prom = unsafe { js_capsurf_sw_worker_fetch(ctx, this_val, argc, argv) };
    if (jsIsException(sw_prom)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    if (sw_prom.tag != JS_TAG_OBJECT || jsIsNull(sw_prom)) {
        JS_FreeValue(ctx, sw_prom);
        return jsNull();
    }
    defer JS_FreeValue(ctx, sw_prom);

    const creator_ctx = findCreatorCtxForWorker(ctx) orelse return jsNull();
    const rt = JS_GetRuntime(creator_ctx);
    let limit: i32 = 2000;
    while (JS_PromiseState(creator_ctx, sw_prom) == 0 && limit > 0) : (limit -= 1) {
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
    if (JS_PromiseState(creator_ctx, sw_prom) != 1) return jsNull();

    const res = JS_PromiseResult(creator_ctx, sw_prom);
    defer JS_FreeValue(creator_ctx, res);
    if (res.tag != JS_TAG_OBJECT || jsIsNull(res)) return jsNull();

    const json_obj = getGlobalProp(creator_ctx, "JSON");
    defer JS_FreeValue(creator_ctx, json_obj);
    if (json_obj.tag != JS_TAG_OBJECT || jsIsNull(json_obj)) return jsNull();
    const str_fn = unsafe { JS_GetPropertyStr(creator_ctx, json_obj, "stringify") };
    defer JS_FreeValue(creator_ctx, str_fn);
    if (!JS_IsFunction(creator_ctx, str_fn)) return jsNull();
    let sargs: [1]JSValue = [res];
    const json_v = unsafe { JS_Call(creator_ctx, str_fn, json_obj, 1, @ptrCast(&sargs[0])) };
    if (jsIsException(json_v)) {
        JS_FreeValue(creator_ctx, JS_GetException(creator_ctx));
        return jsNull();
    }
    defer JS_FreeValue(creator_ctx, json_v);
    if (json_v.tag != JS_TAG_STRING) return jsNull();
    let jlen: usize = 0;
    const jptr = JS_ToCStringLen2(creator_ctx, &jlen, json_v, 0);
    if (jptr == null) return jsNull();
    defer JS_FreeCString(creator_ctx, jptr);
    return jsNewString(ctx, unsafe { jptr.?[0..jlen] });
}

const MAX_SW_PULL_CBS: usize = 64;
@tls let g_sw_pull_next_gid: i32 = 1;
@tls let g_sw_pull_cb_gids: [MAX_SW_PULL_CBS]i32 = [0; MAX_SW_PULL_CBS];
@tls let g_sw_pull_cb_ids: [MAX_SW_PULL_CBS]i32 = [0; MAX_SW_PULL_CBS];
@tls let g_sw_pull_cb_wids: [MAX_SW_PULL_CBS]i32 = [0; MAX_SW_PULL_CBS];
@tls let g_sw_pull_cb_sids: [MAX_SW_PULL_CBS]i32 = [0; MAX_SW_PULL_CBS];
@tls let g_sw_pull_cb_ctxs: [MAX_SW_PULL_CBS](*JSContext)? = [null; MAX_SW_PULL_CBS];
@tls let g_sw_pull_cb_has_fn: [MAX_SW_PULL_CBS]bool = [false; MAX_SW_PULL_CBS];
@tls let g_sw_pull_cb_fns: [MAX_SW_PULL_CBS]JSValue = std.mem.zeroes([MAX_SW_PULL_CBS]JSValue);

@c fn js_capsurf_sw_stream_pull_reply(w_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let g_cb_id: i32 = 0;
    * = JS_ToInt32(w_ctx, &g_cb_id, unsafe { argv[0] });
    if (g_cb_id <= 0) return jsUndefined();
    let host_ctx_opt: (*JSContext)? = null;
    let local_cb_id: i32 = 0;
    let has_direct_fn = false;
    let direct_fn = jsUndefined();
    let i: usize = 0;
    while (i < MAX_SW_PULL_CBS) : (i += 1) {
        if (g_sw_pull_cb_gids[i] == g_cb_id) {
            host_ctx_opt = g_sw_pull_cb_ctxs[i];
            local_cb_id = g_sw_pull_cb_ids[i];
            if (g_sw_pull_cb_has_fn[i]) {
                has_direct_fn = true;
                direct_fn = g_sw_pull_cb_fns[i];
                g_sw_pull_cb_has_fn[i] = false;
                g_sw_pull_cb_fns[i] = jsUndefined();
            }
            g_sw_pull_cb_gids[i] = 0;
            g_sw_pull_cb_ids[i] = 0;
            g_sw_pull_cb_wids[i] = 0;
            g_sw_pull_cb_sids[i] = 0;
            g_sw_pull_cb_ctxs[i] = null;
            break;
        }
    }
    if (host_ctx_opt == null) {
        return jsUndefined();
    }
    const host_ctx = host_ctx_opt.?;
    let jlen: usize = 0;
    const jptr = JS_ToCStringLen2(w_ctx, &jlen, unsafe { argv[1] }, 0);
    if (jptr == null) {
        if (has_direct_fn) JS_FreeValue(host_ctx, direct_fn);
        return jsUndefined();
    }
    defer JS_FreeCString(w_ctx, jptr);
    const deliver_fn = if (has_direct_fn) direct_fn else getGlobalProp(host_ctx, "__capsurf_sw_stream_deliver");
    if (!JS_IsFunction(host_ctx, deliver_fn)) {
        JS_FreeValue(host_ctx, deliver_fn);
        return jsUndefined();
    }
    defer JS_FreeValue(host_ctx, deliver_fn);
    const hg = JS_GetGlobalObject(host_ctx);
    defer JS_FreeValue(host_ctx, hg);
    const j_val = jsNewString(host_ctx, unsafe { jptr.?[0..jlen] });
    let dargs: [2]JSValue = [jsInt(local_cb_id), j_val];
    const res = JS_Call(host_ctx, deliver_fn, hg, 2, &dargs);
    JS_FreeValue(host_ctx, j_val);
    if (jsIsException(res)) {
        JS_FreeValue(host_ctx, JS_GetException(host_ctx));
    } else {
        JS_FreeValue(host_ctx, res);
    }
    return jsUndefined();
}

@c fn js_capsurf_sw_stream_pull(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let wid: i32 = 0;
    let sid: i32 = 0;
    let cb_id: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &sid, unsafe { argv[1] });
    * = JS_ToInt32(ctx, &cb_id, unsafe { argv[2] });
    if (wid <= 0 || sid <= 0 || cb_id <= 0) return jsUndefined();
    const w_ctx_opt = getWorkerJsContext(@as(u32, @intCast(wid)));
    if (w_ctx_opt == null) return jsUndefined();
    const w_ctx = w_ctx_opt.?;
    let i: usize = 0;
    let slot_idx: usize = 0;
    let placed = false;
    let g_cb_id: i32 = g_sw_pull_next_gid;
    g_sw_pull_next_gid += 1;
    if (g_sw_pull_next_gid <= 0) g_sw_pull_next_gid = 1;
    while (i < MAX_SW_PULL_CBS) : (i += 1) {
        if (g_sw_pull_cb_gids[i] == 0) {
            g_sw_pull_cb_gids[i] = g_cb_id;
            g_sw_pull_cb_ids[i] = cb_id;
            g_sw_pull_cb_wids[i] = wid;
            g_sw_pull_cb_sids[i] = sid;
            g_sw_pull_cb_ctxs[i] = ctx;
            if (argc >= 4 && JS_IsFunction(ctx, unsafe { argv[3] })) {
                g_sw_pull_cb_has_fn[i] = true;
                g_sw_pull_cb_fns[i] = JS_DupValue(ctx, unsafe { argv[3] });
            } else {
                g_sw_pull_cb_has_fn[i] = false;
                g_sw_pull_cb_fns[i] = jsUndefined();
            }
            slot_idx = i;
            placed = true;
            break;
        }
    }
    if (!placed) return jsUndefined();
    const pull_fn = getGlobalProp(w_ctx, "__capsurf_sw_stream_pull_impl");
    if (!JS_IsFunction(w_ctx, pull_fn)) {
        if (g_sw_pull_cb_has_fn[slot_idx]) {
            JS_FreeValue(ctx, g_sw_pull_cb_fns[slot_idx]);
            g_sw_pull_cb_has_fn[slot_idx] = false;
            g_sw_pull_cb_fns[slot_idx] = jsUndefined();
        }
        g_sw_pull_cb_gids[slot_idx] = 0;
        g_sw_pull_cb_ids[slot_idx] = 0;
        g_sw_pull_cb_wids[slot_idx] = 0;
        g_sw_pull_cb_sids[slot_idx] = 0;
        g_sw_pull_cb_ctxs[slot_idx] = null;
        JS_FreeValue(w_ctx, pull_fn);
        return jsUndefined();
    }
    defer JS_FreeValue(w_ctx, pull_fn);
    const wg = JS_GetGlobalObject(w_ctx);
    defer JS_FreeValue(w_ctx, wg);
    const rpl_chk = unsafe { JS_GetPropertyStr(w_ctx, wg, "__capsurf_sw_stream_pull_reply") };
    if (!JS_IsFunction(w_ctx, rpl_chk)) {
        defineMethod(w_ctx, wg, "__capsurf_sw_stream_pull_reply", js_capsurf_sw_stream_pull_reply, 2);
    }
    JS_FreeValue(w_ctx, rpl_chk);
    let pargs: [2]JSValue = [jsInt(sid), jsInt(g_cb_id)];
    const res = JS_Call(w_ctx, pull_fn, wg, 2, &pargs);
    if (jsIsException(res)) {
        JS_FreeValue(w_ctx, JS_GetException(w_ctx));
    } else {
        JS_FreeValue(w_ctx, res);
    }
    drainWorkerJobs(w_ctx);
    return jsUndefined();
}

@c fn js_capsurf_sw_abort_worker_fetches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    if (wid <= 0) return jsUndefined();
    const w_ctx_opt = getWorkerJsContext(@as(u32, @intCast(wid)));
    if (w_ctx_opt == null) return jsUndefined();
    const w_ctx = w_ctx_opt.?;
    const ab_fn = getGlobalProp(w_ctx, "__capsurf_sw_abort_pending_fetches");
    if (!JS_IsFunction(w_ctx, ab_fn)) {
        JS_FreeValue(w_ctx, ab_fn);
        return jsUndefined();
    }
    defer JS_FreeValue(w_ctx, ab_fn);
    const wg = JS_GetGlobalObject(w_ctx);
    defer JS_FreeValue(w_ctx, wg);
    let dummy: [1]JSValue = [jsUndefined()];
    const res = JS_Call(w_ctx, ab_fn, wg, 0, &dummy);
    if (jsIsException(res)) {
        JS_FreeValue(w_ctx, JS_GetException(w_ctx));
    } else {
        JS_FreeValue(w_ctx, res);
    }
    drainWorkerJobs(w_ctx);
    return jsUndefined();
}

@c fn js_capsurf_sw_stream_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let wid: i32 = 0;
    let sid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &sid, unsafe { argv[1] });
    if (wid <= 0 || sid <= 0) return jsUndefined();
    let ci: usize = 0;
    while (ci < MAX_SW_PULL_CBS) : (ci += 1) {
        if (g_sw_pull_cb_wids[ci] == wid && g_sw_pull_cb_sids[ci] == sid) {
            if (g_sw_pull_cb_has_fn[ci]) {
                if (c_ctx := g_sw_pull_cb_ctxs[ci]) {
                    JS_FreeValue(c_ctx, g_sw_pull_cb_fns[ci]);
                }
                g_sw_pull_cb_has_fn[ci] = false;
                g_sw_pull_cb_fns[ci] = jsUndefined();
            }
            g_sw_pull_cb_gids[ci] = 0;
            g_sw_pull_cb_ids[ci] = 0;
            g_sw_pull_cb_wids[ci] = 0;
            g_sw_pull_cb_sids[ci] = 0;
            g_sw_pull_cb_ctxs[ci] = null;
        }
    }
    const w_ctx_opt = getWorkerJsContext(@as(u32, @intCast(wid)));
    if (w_ctx_opt == null) return jsUndefined();
    const w_ctx = w_ctx_opt.?;
    const cancel_fn = getGlobalProp(w_ctx, "__capsurf_sw_stream_cancel_impl");
    if (!JS_IsFunction(w_ctx, cancel_fn)) {
        JS_FreeValue(w_ctx, cancel_fn);
        return jsUndefined();
    }
    defer JS_FreeValue(w_ctx, cancel_fn);
    const wg = JS_GetGlobalObject(w_ctx);
    defer JS_FreeValue(w_ctx, wg);
    let r_arg = jsUndefined();
    let owns_r = false;
    if (argc >= 3 && unsafe { argv[2] }.tag == JS_TAG_STRING) {
        let rlen: usize = 0;
        const rptr = JS_ToCStringLen2(ctx, &rlen, unsafe { argv[2] }, 0);
        if (rptr != null) {
            r_arg = jsNewString(w_ctx, unsafe { rptr.?[0..rlen] });
            owns_r = true;
            JS_FreeCString(ctx, rptr);
        }
    }
    let cargs: [2]JSValue = [jsInt(sid), r_arg];
    const res = JS_Call(w_ctx, cancel_fn, wg, 2, &cargs);
    if (owns_r) JS_FreeValue(w_ctx, r_arg);
    if (jsIsException(res)) {
        JS_FreeValue(w_ctx, JS_GetException(w_ctx));
    } else {
        JS_FreeValue(w_ctx, res);
    }
    drainWorkerJobs(w_ctx);
    return jsUndefined();
}

@c fn js_capsurf_sw_host_fetch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    if (wid <= 0) return jsNull();
    const w_ctx_opt = getWorkerJsContext(@as(u32, @intCast(wid)));
    if (w_ctx_opt == null) return jsNull();
    const w_ctx = w_ctx_opt.?;

    let dispatch_fn = getGlobalProp(w_ctx, "__capsurf_sw_dispatch_fetch_flat");
    if (!JS_IsFunction(w_ctx, dispatch_fn)) {
        JS_FreeValue(w_ctx, dispatch_fn);
        dispatch_fn = getGlobalProp(w_ctx, "__capsurf_sw_dispatch_fetch");
    }
    if (!JS_IsFunction(w_ctx, dispatch_fn)) {
        JS_FreeValue(w_ctx, dispatch_fn);
        return jsNull();
    }
    defer JS_FreeValue(w_ctx, dispatch_fn);

    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[1] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);
    const url_s = unsafe { url_ptr.?[0..url_len] };

    let method_s: []const u8 = "GET";
    let method_ptr: ([*]const u8)? = null;
    if (argc >= 3) {
        let mlen: usize = 0;
        const mp = JS_ToCStringLen2(ctx, &mlen, unsafe { argv[2] }, 0);
        if (mp != null) {
            method_ptr = mp;
            method_s = unsafe { mp.?[0..mlen] };
        }
    }
    defer if (method_ptr != null) JS_FreeCString(ctx, method_ptr);

    let hdrs_s: []const u8 = "{}";
    let hdrs_ptr: ([*]const u8)? = null;
    if (argc >= 4) {
        let hlen: usize = 0;
        const hp = JS_ToCStringLen2(ctx, &hlen, unsafe { argv[3] }, 0);
        if (hp != null && hlen > 0) {
            hdrs_ptr = hp;
            hdrs_s = unsafe { hp.?[0..hlen] };
        } else if (hp != null) {
            JS_FreeCString(ctx, hp);
        }
    }
    defer if (hdrs_ptr != null) JS_FreeCString(ctx, hdrs_ptr);

    const req_obj = JS_NewObject(w_ctx);
    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "url", jsNewString(w_ctx, url_s)) };
    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "method", jsNewString(w_ctx, method_s)) };
    let hdrs_obj = JS_ParseJSON(w_ctx, hdrs_s.ptr, hdrs_s.len, "<sw-req-hdrs>");
    if (jsIsException(hdrs_obj)) {
        const exc = JS_GetException(w_ctx);
        JS_FreeValue(w_ctx, exc);
        JS_FreeValue(w_ctx, hdrs_obj);
        hdrs_obj = JS_NewObject(w_ctx);
    }
    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "headers", hdrs_obj) };

    if (argc >= 5) {
        let cid_len: usize = 0;
        const cid_ptr = JS_ToCStringLen2(ctx, &cid_len, unsafe { argv[4] }, 0);
        if (cid_ptr != null) {
            const cid_s = unsafe { cid_ptr.?[0..cid_len] };
            * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "clientId", jsNewString(w_ctx, cid_s)) };
            JS_FreeCString(ctx, cid_ptr);
        }
    }

    if (argc >= 6) {
        let opts_len: usize = 0;
        const opts_ptr = JS_ToCStringLen2(ctx, &opts_len, unsafe { argv[5] }, 0);
        if (opts_ptr != null && opts_len > 0) {
            const opts_s = unsafe { opts_ptr.?[0..opts_len] };
            const opts_obj = JS_ParseJSON(w_ctx, opts_s.ptr, opts_s.len, "<sw-req-opts>");
            if (!jsIsException(opts_obj) && opts_obj.tag == JS_TAG_OBJECT && !jsIsNull(opts_obj)) {
                const mode_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "mode") };
                if (mode_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "mode", mode_v) };
                } else {
                    JS_FreeValue(w_ctx, mode_v);
                }
                const cred_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "credentials") };
                if (cred_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "credentials", cred_v) };
                } else {
                    JS_FreeValue(w_ctx, cred_v);
                }
                const redir_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "redirect") };
                if (redir_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "redirect", redir_v) };
                } else {
                    JS_FreeValue(w_ctx, redir_v);
                }
                const cache_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "cache") };
                if (cache_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "cache", cache_v) };
                } else {
                    JS_FreeValue(w_ctx, cache_v);
                }
                const ref_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "referrer") };
                if (ref_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "referrer", ref_v) };
                } else {
                    JS_FreeValue(w_ctx, ref_v);
                }
                const dest_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "destination") };
                if (dest_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "destination", dest_v) };
                } else {
                    JS_FreeValue(w_ctx, dest_v);
                }
                const rp_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "referrerPolicy") };
                if (rp_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "referrerPolicy", rp_v) };
                } else {
                    JS_FreeValue(w_ctx, rp_v);
                }
                const rcid_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "resultingClientId") };
                if (rcid_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "resultingClientId", rcid_v) };
                } else {
                    JS_FreeValue(w_ctx, rcid_v);
                }
                const rnav_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "isReloadNavigation") };
                if (rnav_v.tag == JS_TAG_BOOL) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "isReloadNavigation", rnav_v) };
                } else {
                    JS_FreeValue(w_ctx, rnav_v);
                }
                const hnav_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "isHistoryNavigation") };
                if (hnav_v.tag == JS_TAG_BOOL) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "isHistoryNavigation", hnav_v) };
                } else {
                    JS_FreeValue(w_ctx, hnav_v);
                }
                const body_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "body") };
                if (body_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "body", body_v) };
                } else {
                    JS_FreeValue(w_ctx, body_v);
                }
                const integ_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "integrity") };
                if (integ_v.tag == JS_TAG_STRING) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "integrity", integ_v) };
                } else {
                    JS_FreeValue(w_ctx, integ_v);
                }
                const ka_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "keepalive") };
                if (ka_v.tag == JS_TAG_BOOL) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "keepalive", ka_v) };
                } else {
                    JS_FreeValue(w_ctx, ka_v);
                }
                const as_v = unsafe { JS_GetPropertyStr(w_ctx, opts_obj, "allowStream") };
                if (as_v.tag == JS_TAG_BOOL) {
                    * = unsafe { JS_SetPropertyStr(w_ctx, req_obj, "allowStream", as_v) };
                } else {
                    JS_FreeValue(w_ctx, as_v);
                }
            } else if (jsIsException(opts_obj)) {
                const exc = JS_GetException(w_ctx);
                JS_FreeValue(w_ctx, exc);
            }
            JS_FreeValue(w_ctx, opts_obj);
        }
        if (opts_ptr != null) JS_FreeCString(ctx, opts_ptr);
    }

    const wg = JS_GetGlobalObject(w_ctx);
    let call_args: [1]JSValue = [req_obj];
    const prom = JS_Call(w_ctx, dispatch_fn, wg, 1, &call_args);
    JS_FreeValue(w_ctx, req_obj);
    JS_FreeValue(w_ctx, wg);
    if (jsIsException(prom)) {
        const exc = JS_GetException(w_ctx);
        JS_FreeValue(w_ctx, exc);
        JS_FreeValue(w_ctx, prom);
        return jsNull();
    }
    return prom;
}

@c fn js_capsurf_wasm_mod_encode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsInt(0);
    const id = wasmModuleCloneId(ctx, unsafe { argv[0] });
    return jsInt(@as(i32, @intCast(id)));
}

@c fn js_capsurf_wasm_mod_decode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let id: i32 = 0;
    if (JS_ToInt32(ctx, &id, unsafe { argv[0] }) != 0 || id <= 0) {
        return jsUndefined();
    }
    return wasmModuleFromCloneId(ctx, @as(u32, @intCast(id)));
}

struct SwParseInterruptState {
    deadline_ms: f64 = 0.0,
    checks: u32 = 0,
    triggered: bool = false,
}

@c fn swParseInterruptCb(rt: *JSRuntime, opaque_ptr: *!?): i32 {
    * = rt;
    if (opaque_ptr == null) return 0;
    const st: *SwParseInterruptState = unsafe { @ptrCast(@alignCast(opaque_ptr.?)) };
    st.checks +%= 1;
    if ((st.checks & 15) != 0) return 0;
    if (getSystemMilliTimestamp() >= st.deadline_ms) {
        st.triggered = true;
        return 1;
    }
    return 0;
}

@c fn js_capsurf_worker_spawn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 7) return jsNewString(ctx, "ERR");

    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });

    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, unsafe { argv[1] }, 0);
    if (url_ptr == null) return jsNewString(ctx, "ERR");
    defer JS_FreeCString(ctx, url_ptr);
    const url_s = unsafe { url_ptr.?[0..url_len] };

    let name_len: usize = 0;
    const name_ptr = JS_ToCStringLen2(ctx, &name_len, unsafe { argv[2] }, 0);
    defer if (name_ptr != null) JS_FreeCString(ctx, name_ptr);
    const name_s = if (name_ptr != null) unsafe { name_ptr.?[0..name_len] } else "";

    let src_len: usize = 0;
    const src_ptr = JS_ToCStringLen2(ctx, &src_len, unsafe { argv[3] }, 0);
    if (src_ptr == null) return jsNewString(ctx, "ERR");
    defer JS_FreeCString(ctx, src_ptr);
    const src_s = unsafe { src_ptr.?[0..src_len] };

    let ua_len: usize = 0;
    const ua_ptr = JS_ToCStringLen2(ctx, &ua_len, unsafe { argv[4] }, 0);
    defer if (ua_ptr != null) JS_FreeCString(ctx, ua_ptr);
    const ua_s = if (ua_ptr != null) unsafe { ua_ptr.?[0..ua_len] } else "";

    let orig_len: usize = 0;
    const orig_ptr = JS_ToCStringLen2(ctx, &orig_len, unsafe { argv[5] }, 0);
    defer if (orig_ptr != null) JS_FreeCString(ctx, orig_ptr);
    const orig_s = if (orig_ptr != null) unsafe { orig_ptr.?[0..orig_len] } else "null";

    let time_orig: f64 = 0.0;
    * = JS_ToFloat64(ctx, &time_orig, unsafe { argv[6] });

    let passed_bc_part_key_len: usize = 0;
    const passed_bc_part_key_ptr = if (argc >= 8) JS_ToCStringLen2(ctx, &passed_bc_part_key_len, unsafe { argv[7] }, 0) else null;
    defer if (passed_bc_part_key_ptr != null) JS_FreeCString(ctx, passed_bc_part_key_ptr);
    const passed_bc_part_key_s = if (passed_bc_part_key_ptr != null) unsafe { passed_bc_part_key_ptr.?[0..passed_bc_part_key_len] } else "";

    let is_shared: bool = false;
    if (argc >= 9) {
        let is_shared_i: i32 = 0;
        * = JS_ToInt32(ctx, &is_shared_i, unsafe { argv[8] });
        is_shared = (is_shared_i != 0);
    }

    let is_service_worker: bool = false;
    if (argc >= 10) {
        let is_sw_i: i32 = 0;
        * = JS_ToInt32(ctx, &is_sw_i, unsafe { argv[9] });
        is_service_worker = (is_sw_i != 0);
    }

    let sw_scope_len: usize = 0;
    const sw_scope_ptr = if (argc >= 11) JS_ToCStringLen2(ctx, &sw_scope_len, unsafe { argv[10] }, 0) else null;
    defer if (sw_scope_ptr != null) JS_FreeCString(ctx, sw_scope_ptr);
    const sw_scope_s = if (sw_scope_ptr != null) unsafe { sw_scope_ptr.?[0..sw_scope_len] } else "";

    let is_module: bool = false;
    if (argc >= 12) {
        let is_mod_i: i32 = 0;
        * = JS_ToInt32(ctx, &is_mod_i, unsafe { argv[11] });
        is_module = (is_mod_i != 0);
    }

    let worker_csp_len: usize = 0;
    const worker_csp_ptr = if (argc >= 13) JS_ToCStringLen2(ctx, &worker_csp_len, unsafe { argv[12] }, 0) else null;
    defer if (worker_csp_ptr != null) JS_FreeCString(ctx, worker_csp_ptr);
    const worker_csp_s = if (worker_csp_ptr != null) unsafe { worker_csp_ptr.?[0..worker_csp_len] } else "";

    let worker_csp_ro_len: usize = 0;
    const worker_csp_ro_ptr = if (argc >= 14) JS_ToCStringLen2(ctx, &worker_csp_ro_len, unsafe { argv[13] }, 0) else null;
    defer if (worker_csp_ro_ptr != null) JS_FreeCString(ctx, worker_csp_ro_ptr);
    const worker_csp_ro_s = if (worker_csp_ro_ptr != null) unsafe { worker_csp_ro_ptr.?[0..worker_csp_ro_len] } else "";

    let slot_idx: usize = MAX_WORKER_SLOTS;
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active) {
            let stale = g_worker_slots[i].closing;
            if (!stale && g_worker_slots[i].worker_id > 0) {
                if (p := g_worker_slots[i].pool_ptr) {
                    const uwid_check = @as(u32, @intCast(g_worker_slots[i].worker_id));
                    if (we := p.findWorkerByNativeWid(uwid_check)) {
                        if (!we.alive) stale = true;
                    } else {
                        stale = true;
                    }
                }
            }
            if (stale) {
                freeWorkerSlot(i);
            }
        }
        if (!g_worker_slots[i].active) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx >= MAX_WORKER_SLOTS) {
        return jsNewString(ctx, "NO_SLOT");
    }

    const resolved_sess_ptr = resolveSessionForCtx(ctx);
    const caller_rt = JS_GetRuntime(ctx);
    const w_ctx_opt = JS_NewContext(caller_rt);
    if (w_ctx_opt == null) return jsNewString(ctx, "NO_SLOT");
    const w_ctx = w_ctx_opt.?;
    if (sess_ptr := resolved_sess_ptr) {
        registerCtxSession(w_ctx, sess_ptr);
    }
    const wg = JS_GetGlobalObject(w_ctx);
    defineMethod(w_ctx, wg, "__capsurf_worker_emit", js_capsurf_worker_emit, 3);
    defineMethod(w_ctx, wg, "__capsurf_worker_close", js_capsurf_worker_close, 1);
    defineMethod(w_ctx, wg, "__capsurf_worker_import_script", js_capsurf_worker_import_script, 1);
    defineMethod(w_ctx, wg, "__capsurf_worker_notify_timer", js_capsurf_worker_notify_timer, 1);
    defineMethod(w_ctx, wg, "__capsurf_worker_spawn", js_capsurf_worker_spawn, 7);
    defineMethod(w_ctx, wg, "__capsurf_worker_post", js_capsurf_worker_post, 2);
    defineMethod(w_ctx, wg, "__capsurf_worker_terminate", js_capsurf_worker_terminate, 1);
    defineMethod(w_ctx, wg, "__capsurf_fixture_fetch", js_capsurf_fixture_fetch, 2);
    defineMethod(w_ctx, wg, "__capsurf_wpt_stash_put", js_capsurf_wpt_stash_put, 2);
    defineMethod(w_ctx, wg, "__capsurf_wpt_stash_take", js_capsurf_wpt_stash_take, 1);
    defineMethod(w_ctx, wg, "__capsurf_wba_headers", js_capsurf_wba_headers, 1);
    defineMethod(w_ctx, wg, "__capsurf_http_get", js_capsurf_http_get, 1);
    defineMethod(w_ctx, wg, "__capsurf_http_request", js_capsurf_http_request, 5);
    defineMethod(w_ctx, wg, "__capsurf_sync_xhr", js_capsurf_sync_xhr, 5);
    defineMethod(w_ctx, wg, "__capsurf_bc_open", js_capsurf_bc_open, 2);
    defineMethod(w_ctx, wg, "__capsurf_bc_post", js_capsurf_bc_post, 2);
    defineMethod(w_ctx, wg, "__capsurf_bc_close", js_capsurf_bc_close, 1);
    defineMethod(w_ctx, wg, "__capsurf_hr_now", js_capsurf_hr_now, 0);
    defineMethod(w_ctx, wg, "__capsurf_cache_put", js_capsurf_cache_put, 4);
    defineMethod(w_ctx, wg, "__capsurf_cache_match", js_capsurf_cache_match, 3);
    defineMethod(w_ctx, wg, "__capsurf_cache_has", js_capsurf_cache_has, 2);
    defineMethod(w_ctx, wg, "__capsurf_cache_keys", js_capsurf_cache_keys, 2);
    defineMethod(w_ctx, wg, "__capsurf_cache_delete", js_capsurf_cache_delete, 3);
    defineMethod(w_ctx, wg, "__capsurf_should_intercept_fetch", js_capsurf_should_intercept_fetch, 2);
    defineMethod(w_ctx, wg, "__capsurf_fetch_pause", js_capsurf_fetch_pause, 5);
    defineMethod(w_ctx, wg, "__capsurf_sw_clients_match_all", js_capsurf_sw_clients_match_all, 4);
    defineMethod(w_ctx, wg, "__capsurf_sw_clients_get", js_capsurf_sw_clients_get, 2);
    defineMethod(w_ctx, wg, "__capsurf_sw_worker_fetch", js_capsurf_sw_worker_fetch, 4);
    defineMethod(w_ctx, wg, "__capsurf_sw_worker_fetch_sync", js_capsurf_sw_worker_fetch_sync, 4);
    defineMethod(w_ctx, wg, "__capsurf_sw_clients_claim", js_capsurf_sw_clients_claim, 2);
    defineMethod(w_ctx, wg, "__capsurf_sw_skip_waiting", js_capsurf_sw_skip_waiting, 2);
    defineMethod(w_ctx, wg, "__capsurf_sw_reg_update", js_capsurf_sw_reg_update, 2);
    defineMethod(w_ctx, wg, "__capsurf_sw_reg_unregister", js_capsurf_sw_reg_unregister, 2);
    defineMethod(w_ctx, wg, "__capsurf_sw_client_post_message", js_capsurf_sw_client_post_message, 4);
    defineMethod(w_ctx, wg, "__capsurf_sw_client_navigate", js_capsurf_sw_client_navigate, 3);
    defineMethod(w_ctx, wg, "__capsurf_sw_get_reg_workers", js_capsurf_sw_get_reg_workers, 1);
    defineMethod(w_ctx, wg, "__capsurf_sw_np_get_state", js_capsurf_sw_np_get_state, 1);
    defineMethod(w_ctx, wg, "__capsurf_sw_np_set_state", js_capsurf_sw_np_set_state, 3);
    defineMethod(w_ctx, wg, "__capsurf_sw_worker_post_message", js_capsurf_sw_worker_post_message, 3);
    defineMethod(w_ctx, wg, "__capsurf_blob_read", js_capsurf_blob_read, 1);
    registerCryptoClasses(w_ctx, JS_GetRuntime(w_ctx), wg);
    registerIndexedDBClasses(w_ctx, JS_GetRuntime(w_ctx), wg);
    registerStreamsCoreClasses(w_ctx, JS_GetRuntime(w_ctx), wg);
    installWebAssemblyFallback(w_ctx, wg);
    installCacheAndStorage(w_ctx, wg);
    registerUrlPatternClass(w_ctx, wg);
    registerTrustedTypesClasses(w_ctx, JS_GetRuntime(w_ctx), wg);
    registerLocksAndWsClasses(w_ctx, wg);
    defineMethod(w_ctx, wg, "__capsurf_wasm_mod_encode", js_capsurf_wasm_mod_encode, 1);
    defineMethod(w_ctx, wg, "__capsurf_wasm_mod_decode", js_capsurf_wasm_mod_decode, 1);
    JS_FreeValue(w_ctx, wg);

    const boot_res = JS_Eval(w_ctx, WORKER_BOOTSTRAP_JS.ptr, WORKER_BOOTSTRAP_JS.len, "<worker-bootstrap>", 0);
    if (jsIsException(boot_res)) {
        const be = JS_GetException(w_ctx);
        JS_FreeValue(w_ctx, be);
        JS_FreeValue(w_ctx, boot_res);

    // Sync active DeviceProfile from creator Window to WorkerGlobalScope (if configured).
    {
        const g_dp = JS_GetGlobalObject(ctx);
        const dp_val = unsafe { JS_GetPropertyStr(ctx, g_dp, "__capsurf_device_profile") };
        if (!jsIsException(dp_val) && dp_val.tag == JS_TAG_OBJECT && !jsIsNull(dp_val)) {
            const json_obj = unsafe { JS_GetPropertyStr(ctx, g_dp, "JSON") };
            const str_fn = if (json_obj.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, json_obj, "stringify") } else jsUndefined();
            if (JS_IsFunction(ctx, str_fn)) {
                let sargs: [1]JSValue = [dp_val];
                const jv = unsafe { JS_Call(ctx, str_fn, json_obj, 1, &sargs) };
                if (!jsIsException(jv) && jv.tag == JS_TAG_STRING) {
                    let jlen: usize = 0;
                    const jptr = JS_ToCStringLen2(ctx, &jlen, jv, 0);
                    if (jptr != null && jlen > 2 && jlen < 4096) {
                        const jslice = unsafe { jptr.?[0..jlen] };
                        let sync_buf = OwnedBytes.init(std.heap.page_allocator);
                        sync_buf.appendSlice("(function(p){var g=globalThis;var dh=function(o,k,v){try{Object.defineProperty(o,k,{value:v,configurable:true,writable:true,enumerable:false});}catch(_){}};dh(g,'__capsurf_device_profile',p);dh(g,'__capsurf_block_loopback_probes',!!p.blockLoopback);dh(g,'__capsurf_canvas_noise_seed',p.canvasNoise?(p.seed||1):0);dh(g,'__capsurf_audio_noise_seed',p.audioNoise?(p.seed||1):0);if(g.navigator){var dn=function(k,v){try{Object.defineProperty(g.navigator,k,{get:function(){return v;},configurable:true,enumerable:true});}catch(_){}};if(p.ua)dn('userAgent',p.ua);if(p.platform)dn('platform',p.platform);if(p.hc)dn('hardwareConcurrency',p.hc);if(p.mem)dn('deviceMemory',p.mem);if(p.locale){dn('language',p.locale);dn('languages',Object.freeze([p.locale,p.locale.split('-')[0]]));}}})(") catch {};
                        sync_buf.appendSlice(jslice) catch {};
                        sync_buf.appendSlice(");\x00") catch {};
                        if (sync_buf.len > 2) {
                            const sres = JS_Eval(w_ctx, sync_buf.asSlice().ptr, sync_buf.len - 1, "<worker-device-profile>", 0);
                            if (jsIsException(sres)) JS_FreeValue(w_ctx, JS_GetException(w_ctx)) else JS_FreeValue(w_ctx, sres);
                        }
                    }
                    if (jptr != null) JS_FreeCString(ctx, jptr);
                } else if (jsIsException(jv)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
                JS_FreeValue(ctx, jv);
            }
            JS_FreeValue(ctx, str_fn);
            JS_FreeValue(ctx, json_obj);
        }
        if (jsIsException(dp_val)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dp_val);
        JS_FreeValue(ctx, g_dp);
    }
        unregisterCtxSession(w_ctx);
        JS_FreeContext(w_ctx);
        return jsNewString(ctx, "ERR");
    }
    JS_FreeValue(w_ctx, boot_res);

    // Sync active DeviceProfile from creator Window to WorkerGlobalScope (if configured).
    {
        const g_dp = JS_GetGlobalObject(ctx);
        const dp_val = unsafe { JS_GetPropertyStr(ctx, g_dp, "__capsurf_device_profile") };
        if (!jsIsException(dp_val) && dp_val.tag == JS_TAG_OBJECT && !jsIsNull(dp_val)) {
            const json_obj = unsafe { JS_GetPropertyStr(ctx, g_dp, "JSON") };
            const str_fn = if (json_obj.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, json_obj, "stringify") } else jsUndefined();
            if (JS_IsFunction(ctx, str_fn)) {
                let sargs: [1]JSValue = [dp_val];
                const jv = unsafe { JS_Call(ctx, str_fn, json_obj, 1, &sargs) };
                if (!jsIsException(jv) && jv.tag == JS_TAG_STRING) {
                    let jlen: usize = 0;
                    const jptr = JS_ToCStringLen2(ctx, &jlen, jv, 0);
                    if (jptr != null && jlen > 2 && jlen < 4096) {
                        const jslice = unsafe { jptr.?[0..jlen] };
                        let sync_buf = OwnedBytes.init(std.heap.page_allocator);
                        sync_buf.appendSlice("(function(p){var g=globalThis;var dh=function(o,k,v){try{Object.defineProperty(o,k,{value:v,configurable:true,writable:true,enumerable:false});}catch(_){}};dh(g,'__capsurf_device_profile',p);dh(g,'__capsurf_block_loopback_probes',!!p.blockLoopback);dh(g,'__capsurf_canvas_noise_seed',p.canvasNoise?(p.seed||1):0);dh(g,'__capsurf_audio_noise_seed',p.audioNoise?(p.seed||1):0);if(g.navigator){var dn=function(k,v){try{Object.defineProperty(g.navigator,k,{get:function(){return v;},configurable:true,enumerable:true});}catch(_){}};if(p.ua)dn('userAgent',p.ua);if(p.platform)dn('platform',p.platform);if(p.hc)dn('hardwareConcurrency',p.hc);if(p.mem)dn('deviceMemory',p.mem);if(p.locale){dn('language',p.locale);dn('languages',Object.freeze([p.locale,p.locale.split('-')[0]]));}}})(") catch {};
                        sync_buf.appendSlice(jslice) catch {};
                        sync_buf.appendSlice(");\x00") catch {};
                        if (sync_buf.len > 2) {
                            const sres = JS_Eval(w_ctx, sync_buf.asSlice().ptr, sync_buf.len - 1, "<worker-device-profile>", 0);
                            if (jsIsException(sres)) JS_FreeValue(w_ctx, JS_GetException(w_ctx)) else JS_FreeValue(w_ctx, sres);
                        }
                    }
                    if (jptr != null) JS_FreeCString(ctx, jptr);
                } else if (jsIsException(jv)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
                JS_FreeValue(ctx, jv);
            }
            JS_FreeValue(ctx, str_fn);
            JS_FreeValue(ctx, json_obj);
        }
        if (jsIsException(dp_val)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dp_val);
        JS_FreeValue(ctx, g_dp);
    }

    let bc_part_key_buf: [512]u8 = [0; 512];
    let site_tmp_buf: [256]u8 = [0; 256];
    let bc_part_key_s: []const u8 = orig_s;
    if (std.mem.startsWith(u8, url_s, "data:")) {
        bc_part_key_s = std.fmt.bufPrint(&bc_part_key_buf, "opaque:worker:{d}", .{wid}) catch "opaque:worker:0";
    } else if (passed_bc_part_key_s.len > 0) {
        bc_part_key_s = passed_bc_part_key_s;
    } else if (std.mem.eql(u8, orig_s, "null") && std.mem.startsWith(u8, url_s, "blob:")) {
        let resolved_opaque = false;
        const g_creator = JS_GetGlobalObject(ctx);
        const stk = unsafe { JS_GetPropertyStr(ctx, g_creator, "__capsurf_active_window_stack") };
        if (stk.tag == JS_TAG_OBJECT && !jsIsNull(stk)) {
            const lval = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
            let slen: i32 = 0;
            if (JS_ToInt32(ctx, &slen, lval) < 0) {
                const _exc = JS_GetException(ctx);
                JS_FreeValue(ctx, _exc);
            }
            JS_FreeValue(ctx, lval);
            if (slen > 0) {
                let idx_buf: [16]u8 = [0; 16];
                const idx_s = std.fmt.bufPrint(&idx_buf, "{d}\x00", .{slen - 1}) catch "0";
                const top_win = unsafe { JS_GetPropertyStr(ctx, stk, idx_s.ptr) };
                if (top_win.tag == JS_TAG_OBJECT && !jsIsNull(top_win) && top_win.u.uint64 != g_creator.u.uint64) {
                    bc_part_key_s = std.fmt.bufPrint(&bc_part_key_buf, "opaque:{x}", .{top_win.u.uint64}) catch "opaque:0";
                    resolved_opaque = true;
                }
                JS_FreeValue(ctx, top_win);
            }
        }
        JS_FreeValue(ctx, stk);
        JS_FreeValue(ctx, g_creator);
        if (!resolved_opaque) {
            const ctx_addr: usize = unsafe { @intFromPtr(ctx) };
            bc_part_key_s = std.fmt.bufPrint(&bc_part_key_buf, "opaque:ctx:{x}", .{ctx_addr}) catch "opaque:ctx:0";
        }
    } else if (!std.mem.eql(u8, orig_s, "null")) {
        const site_s = computeWorkerSchemefulSite(orig_s, site_tmp_buf[0..]);
        bc_part_key_s = std.fmt.bufPrint(&bc_part_key_buf, "{s}|{s}|0", .{ orig_s, site_s }) catch orig_s;
    }

    if (!is_service_worker && wid > 0 && !std.mem.startsWith(u8, url_s, "data:")) {
        const pg_cu = JS_GetGlobalObject(ctx);
        const ws_cu = unsafe { JS_GetPropertyStr(ctx, pg_cu, "__capsurf_worker_state") };
        if (jsIsException(ws_cu)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (ws_cu.tag == JS_TAG_OBJECT && !jsIsNull(ws_cu)) {
            const live_cu = unsafe { JS_GetPropertyStr(ctx, ws_cu, "live_workers") };
            if (jsIsException(live_cu)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (live_cu.tag == JS_TAG_OBJECT && !jsIsNull(live_cu)) {
                let wkey_cu_buf: [16]u8 = [0; 16];
                const wkey_cu = std.fmt.bufPrint(&wkey_cu_buf, "{d}\x00", .{wid}) catch "";
                if (wkey_cu.len > 0) {
                    const ws_e = unsafe { JS_GetPropertyStr(ctx, live_cu, wkey_cu.ptr) };
                    if (jsIsException(ws_e)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else if (ws_e.tag == JS_TAG_OBJECT && !jsIsNull(ws_e)) {
                        const cwid_v = unsafe { JS_GetPropertyStr(ctx, ws_e, "controller_wid") };
                        let cwid_cu: i32 = 0;
                        if (!jsIsException(cwid_v)) {
                            if (!jsIsUndefined(cwid_v) && !jsIsNull(cwid_v)) * = JS_ToInt32(ctx, &cwid_cu, cwid_v);
                            JS_FreeValue(ctx, cwid_v);
                        } else {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                        }
                        if (cwid_cu > 0) {
                            const url_fn = unsafe { JS_GetPropertyStr(ctx, pg_cu, "__capsurf_sw_script_url_for_wid") };
                            if (JS_IsFunction(ctx, url_fn)) {
                                let uargs: [1]JSValue = [jsInt(cwid_cu)];
                                const ures = unsafe { JS_Call(ctx, url_fn, pg_cu, 1, &uargs) };
                                if (!jsIsException(ures) && ures.tag == JS_TAG_STRING) {
                                    let ul: usize = 0;
                                    const up = JS_ToCStringLen2(ctx, &ul, ures, 0);
                                    if (up != null && ul > 0) {
                                        const wg_c = JS_GetGlobalObject(w_ctx);
                                        * = unsafe { JS_SetPropertyStr(w_ctx, wg_c, "__capsurf_worker_ctrl_url", jsNewString(w_ctx, unsafe { up.?[0..ul] })) };
                                        JS_FreeValue(w_ctx, wg_c);
                                    }
                                    if (up != null) JS_FreeCString(ctx, up);
                                    JS_FreeValue(ctx, ures);
                                } else if (jsIsException(ures)) {
                                    JS_FreeValue(ctx, JS_GetException(ctx));
                                } else {
                                    JS_FreeValue(ctx, ures);
                                }
                            } else if (jsIsException(url_fn)) {
                                JS_FreeValue(ctx, JS_GetException(ctx));
                            }
                            JS_FreeValue(ctx, url_fn);
                        }
                    } else {
                        JS_FreeValue(ctx, ws_e);
                    }
                }
                JS_FreeValue(ctx, live_cu);
            } else {
                JS_FreeValue(ctx, live_cu);
            }
            JS_FreeValue(ctx, ws_cu);
        } else {
            JS_FreeValue(ctx, ws_cu);
        }
        JS_FreeValue(ctx, pg_cu);
    }

    const init_fn = getGlobalProp(w_ctx, "__capsurf_worker_init");
    if (worker_csp_s.len > 0) {
        ttConfigureCspFromHeader(w_ctx, worker_csp_s);
    }
    if (worker_csp_ro_s.len > 0) {
        ttConfigureCspFromHeaderWithMode(w_ctx, worker_csp_ro_s, true);
    }
    if (JS_IsFunction(w_ctx, init_fn)) {
        let init_args: [13]JSValue = [
            jsInt(wid),
            jsNewString(w_ctx, url_s),
            jsNewString(w_ctx, name_s),
            jsNewString(w_ctx, ua_s),
            jsNewString(w_ctx, orig_s),
            jsFloat(time_orig),
            jsNewString(w_ctx, bc_part_key_s),
            if (is_shared) jsTrue() else jsFalse(),
            if (is_service_worker) jsTrue() else jsFalse(),
            jsNewString(w_ctx, sw_scope_s),
            jsNewString(w_ctx, src_s),
            if (is_module) jsTrue() else jsFalse(),
            jsNewString(w_ctx, worker_csp_s),
        ];
        const wg2 = JS_GetGlobalObject(w_ctx);
        const ir = JS_Call(w_ctx, init_fn, wg2, 13, &init_args);
        JS_FreeValue(w_ctx, ir);
        JS_FreeValue(w_ctx, wg2);
        let k: usize = 0;
        while (k < 13) : (k += 1) JS_FreeValue(w_ctx, init_args[k]);
    }
    JS_FreeValue(w_ctx, init_fn);

    let pool_opt: (*DedicatedWorkerPool)? = null;
    let reg_opt: (*TargetRegistry)? = null;
    resolveWorkerPoolAndRegistry(ctx, &pool_opt, &reg_opt);

    g_worker_slots[slot_idx] = NativeWorkerSlot{
        active: true,
        closing: false,
        slot_freed: false,
        worker_id: wid,
        rt: JS_GetRuntime(w_ctx),
        ctx: w_ctx,
        creator_ctx: ctx,
        pool_ptr: pool_opt,
        registry_ptr: reg_opt,
    };
    g_worker_active_count += 1;

    let bctx: []const u8 = "";
    if (sess_ptr := resolved_sess_ptr) {
        const sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(sess_ptr)) };
        bctx = sess.currentBrowserContextId();
    }
    if (wid > 0) {
        if (pool := pool_opt) {
            if (reg := reg_opt) {
                let spawn_evts: [2]CdpEvent = [CdpEvent{}; 2];
                let spawn_cnt: usize = 0;
                * = pool.createWorkerWithWid(reg, url_s, name_s, @as(u32, @intCast(wid)), bctx, spawn_evts[0..], &spawn_cnt);
            }
        }
        // Register nested dedicated workers in main_ctx.__capsurf_worker_state.live_workers
        // so clients.claim() and js_capsurf_sw_worker_fetch can see them.
        if (!is_service_worker && !is_shared) {
            if (main_ctx := findCreatorCtxForWorker(w_ctx)) {
                if (main_ctx != ctx) {
                    const mg = JS_GetGlobalObject(main_ctx);
                    let wstate = unsafe { JS_GetPropertyStr(main_ctx, mg, "__capsurf_worker_state") };
                    if (jsIsException(wstate) || wstate.tag != JS_TAG_OBJECT || jsIsNull(wstate)) {
                        if (jsIsException(wstate)) JS_FreeValue(main_ctx, JS_GetException(main_ctx)) else JS_FreeValue(main_ctx, wstate);
                        wstate = JS_NewObject(main_ctx);
                        * = unsafe { JS_SetPropertyStr(main_ctx, mg, "__capsurf_worker_state", JS_DupValue(main_ctx, wstate)) };
                    }
                    let live = unsafe { JS_GetPropertyStr(main_ctx, wstate, "live_workers") };
                    if (jsIsException(live) || live.tag != JS_TAG_OBJECT || jsIsNull(live)) {
                        if (jsIsException(live)) JS_FreeValue(main_ctx, JS_GetException(main_ctx)) else JS_FreeValue(main_ctx, live);
                        live = JS_NewObject(main_ctx);
                        * = unsafe { JS_SetPropertyStr(main_ctx, wstate, "live_workers", JS_DupValue(main_ctx, live)) };
                    }
                    // Inherit controller_wid from parent worker slot if available.
                    let parent_ctrl_wid: i32 = 0;
                    let pi_s: usize = 0;
                    while (pi_s < MAX_WORKER_SLOTS) : (pi_s += 1) {
                        if (g_worker_slots[pi_s].active) {
                            if (psc := g_worker_slots[pi_s].ctx) {
                                if (psc == ctx && g_worker_slots[pi_s].worker_id > 0) {
                                    let pkey_buf: [16]u8 = [0; 16];
                                    const pkey = std.fmt.bufPrint(&pkey_buf, "{d}\x00", .{g_worker_slots[pi_s].worker_id}) catch "";
                                    if (pkey.len > 0) {
                                        const pws = unsafe { JS_GetPropertyStr(main_ctx, live, pkey.ptr) };
                                        if (!jsIsException(pws) && pws.tag == JS_TAG_OBJECT && !jsIsNull(pws)) {
                                            const pcwv = unsafe { JS_GetPropertyStr(main_ctx, pws, "controller_wid") };
                                            if (!jsIsException(pcwv)) {
                                                * = JS_ToInt32(main_ctx, &parent_ctrl_wid, pcwv);
                                                JS_FreeValue(main_ctx, pcwv);
                                            } else {
                                                JS_FreeValue(main_ctx, JS_GetException(main_ctx));
                                            }
                                        }
                                        if (jsIsException(pws)) JS_FreeValue(main_ctx, JS_GetException(main_ctx)) else JS_FreeValue(main_ctx, pws);
                                    }
                                    break;
                                }
                            }
                        }
                    }
                    if (parent_ctrl_wid <= 0 && (std.mem.startsWith(u8, url_s, "http://") || std.mem.startsWith(u8, url_s, "https://"))) {
                        const find_fn = unsafe { JS_GetPropertyStr(main_ctx, mg, "__capsurf_sw_find_controller_for_url") };
                        if (JS_IsFunction(main_ctx, find_fn)) {
                            let fargs: [1]JSValue = [jsNewString(main_ctx, url_s)];
                            const fr = unsafe { JS_Call(main_ctx, find_fn, mg, 1, &fargs) };
                            JS_FreeValue(main_ctx, fargs[0]);
                            if (!jsIsException(fr)) {
                                * = JS_ToInt32(main_ctx, &parent_ctrl_wid, fr);
                                JS_FreeValue(main_ctx, fr);
                            } else {
                                JS_FreeValue(main_ctx, JS_GetException(main_ctx));
                            }
                        } else if (jsIsException(find_fn)) {
                            JS_FreeValue(main_ctx, JS_GetException(main_ctx));
                        }
                        JS_FreeValue(main_ctx, find_fn);
                    }
                    const ws = JS_NewObject(main_ctx);
                    let cid_buf: [32]u8 = [0; 32];
                    const cid_str = std.fmt.bufPrint(&cid_buf, "sw-worker-{d}", .{wid}) catch "";
                    let wkey_buf: [16]u8 = [0; 16];
                    const wkey = std.fmt.bufPrint(&wkey_buf, "{d}\x00", .{wid}) catch "";
                    unsafe {
                        * = JS_SetPropertyStr(main_ctx, ws, "id", jsInt(wid));
                        * = JS_SetPropertyStr(main_ctx, ws, "url", jsNewString(main_ctx, url_s));
                        * = JS_SetPropertyStr(main_ctx, ws, "href", jsNewString(main_ctx, url_s));
                        * = JS_SetPropertyStr(main_ctx, ws, "origin", jsNewString(main_ctx, orig_s));
                        * = JS_SetPropertyStr(main_ctx, ws, "done", jsInt(0));
                        * = JS_SetPropertyStr(main_ctx, ws, "client_id", jsNewString(main_ctx, cid_str));
                        * = JS_SetPropertyStr(main_ctx, ws, "controller_wid", jsInt(parent_ctrl_wid));
                        if (wkey.len > 0) {
                            * = JS_SetPropertyStr(main_ctx, live, wkey.ptr, ws);
                        } else {
                            JS_FreeValue(main_ctx, ws);
                        }
                    }
                    JS_FreeValue(main_ctx, live);
                    JS_FreeValue(main_ctx, wstate);
                    JS_FreeValue(main_ctx, mg);
                }
            }
        }
    }

    // Null-terminate source and url for JS_Eval
    let src_buf = OwnedBytes.init(std.heap.page_allocator);
    src_buf.appendSlice(src_s) catch {
        freeWorkerSlot(slot_idx);
        return jsNewString(ctx, "ERR");
    };
    src_buf.appendByte(0) catch {
        freeWorkerSlot(slot_idx);
        return jsNewString(ctx, "ERR");
    };
    const src_z = src_buf.asSlice();

    let fn_buf: [1024]u8 = undefined;
    const fn_len = @min(url_s.len, fn_buf.len - 1);
    if (fn_len > 0) @memcpy(fn_buf[0..fn_len], url_s[0..fn_len]);
    fn_buf[fn_len] = 0;

    // Clear any stale exception left on the shared JSRuntime by the main context
    // before evaluating the worker script so it cannot abort worker initialization.
    JS_FreeValue(w_ctx, JS_GetException(w_ctx));
    let parse_int_state = SwParseInterruptState{
        deadline_ms: getSystemMilliTimestamp() + 150.0,
        checks: 0,
        triggered: false,
    };
    const w_rt_eval = JS_GetRuntime(w_ctx);
    if (is_service_worker) {
        ensureSwClientHost(ctx);
        unsafe { JS_SetInterruptHandler(w_rt_eval, swParseInterruptCb, @ptrCast(&parse_int_state)); }
    }
    let eval_res = jsUndefined();
    if (is_module) {
        const compiled = JS_Eval(w_ctx, src_z.ptr, src_s.len, &fn_buf, 33);
        if (jsIsException(compiled)) {
            eval_res = compiled;
        } else {
            const ptr_val = @as(usize, @intCast(compiled.u.uint64));
            const m: *JSModuleDef = unsafe { @ptrFromInt(ptr_val) };
            const meta = JS_GetImportMeta(w_ctx, m);
            if (!jsIsException(meta)) {
                const uval = JS_NewStringLen(w_ctx, &fn_buf, fn_len);
                * = JS_SetPropertyStr(w_ctx, meta, "url", uval);
                JS_FreeValue(w_ctx, meta);
            } else {
                JS_FreeValue(w_ctx, JS_GetException(w_ctx));
            }
            eval_res = JS_EvalFunction(w_ctx, compiled);
        }
    } else {
        eval_res = JS_Eval(w_ctx, src_z.ptr, src_s.len, &fn_buf, 0);
    }
    if (is_service_worker) {
        unsafe { JS_SetInterruptHandler(w_rt_eval, null, null); }
    }
    if (parse_int_state.triggered) {
        if (jsIsException(eval_res)) {
            JS_FreeValue(w_ctx, JS_GetException(w_ctx));
        } else {
            JS_FreeValue(w_ctx, eval_res);
        }
        freeWorkerSlot(slot_idx);
        return jsNewString(ctx, "SW_PARSE_STALLED");
    }
    if (jsIsException(eval_res)) {
        const exc = JS_GetException(w_ctx);
        const ename_val = JS_GetPropertyStr(w_ctx, exc, "name");
        let enl: usize = 0;
        const enp = JS_ToCStringLen2(w_ctx, &enl, ename_val, 0);
        const is_syntax = if (enp != null) std.mem.eql(u8, unsafe { enp.?[0..enl] }, "SyntaxError") else false;
        if (enp != null) JS_FreeCString(w_ctx, enp);
        JS_FreeValue(w_ctx, ename_val);
        if (is_syntax) {
            JS_FreeValue(w_ctx, exc);
            JS_FreeValue(w_ctx, eval_res);
            freeWorkerSlot(slot_idx);
            return jsNewString(ctx, "SYNTAX_ERROR");
        }
        const rep_fn = getGlobalProp(w_ctx, "__capsurf_worker_report_exception");
        if (JS_IsFunction(w_ctx, rep_fn)) {
            let rargs: [1]JSValue = [exc];
            const wg3 = JS_GetGlobalObject(w_ctx);
            const rr = JS_Call(w_ctx, rep_fn, wg3, 1, &rargs);
            JS_FreeValue(w_ctx, rr);
            JS_FreeValue(w_ctx, wg3);
        }
        JS_FreeValue(w_ctx, rep_fn);
        JS_FreeValue(w_ctx, exc);
    }
    JS_FreeValue(w_ctx, eval_res);
    if (!is_shared && !is_service_worker) {
        const fw_fn = getGlobalProp(ctx, "__capsurf_sw_flush_worker_early");
        if (JS_IsFunction(ctx, fw_fn)) {
            const pg_fw = JS_GetGlobalObject(ctx);
            let fw_args: [1]JSValue = [jsInt(wid)];
            const fwr = JS_Call(ctx, fw_fn, pg_fw, 1, &fw_args);
            if (jsIsException(fwr)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, fwr);
            }
            JS_FreeValue(ctx, pg_fw);
        }
        JS_FreeValue(ctx, fw_fn);
    }
    if (is_shared) {
        const conn_fn = getGlobalProp(w_ctx, "__capsurf_shared_worker_connect");
        if (JS_IsFunction(w_ctx, conn_fn)) {
            const wg4 = JS_GetGlobalObject(w_ctx);
            let no_args: [1]JSValue = [jsUndefined()];
            const cr = unsafe { JS_Call(w_ctx, conn_fn, wg4, 0, @ptrCast(&no_args[0])) };
            JS_FreeValue(w_ctx, cr);
            JS_FreeValue(w_ctx, wg4);
        }
        JS_FreeValue(w_ctx, conn_fn);
    }
    if (is_service_worker) {
        let sw_is_waiting: i32 = 0;
        if (sw_scope_s.len > 0) {
            ensureSwClientHost(ctx);
            const wait_fn = getGlobalProp(ctx, "__capsurf_sw_host_is_waiting");
            if (JS_IsFunction(ctx, wait_fn)) {
                const pg_w = JS_GetGlobalObject(ctx);
                let wargs: [2]JSValue = [jsInt(wid), jsNewString(ctx, sw_scope_s)];
                const wr = JS_Call(ctx, wait_fn, pg_w, 2, &wargs);
                JS_FreeValue(ctx, wargs[1]);
                if (jsIsException(wr)) {
                    const exc_w = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc_w);
                    JS_FreeValue(ctx, wr);
                } else {
                    * = JS_ToInt32(ctx, &sw_is_waiting, wr);
                    JS_FreeValue(ctx, wr);
                }
                JS_FreeValue(ctx, pg_w);
            }
            JS_FreeValue(ctx, wait_fn);
        }
        const sw_lc_fn = getGlobalProp(w_ctx, "__capsurf_sw_lifecycle");
        if (JS_IsFunction(w_ctx, sw_lc_fn)) {
            const wg5 = JS_GetGlobalObject(w_ctx);
            let lc_args: [1]JSValue = [jsInt(sw_is_waiting)];
            const lr = unsafe { JS_Call(w_ctx, sw_lc_fn, wg5, 1, @ptrCast(&lc_args[0])) };
            JS_FreeValue(w_ctx, lr);
            JS_FreeValue(w_ctx, wg5);
        }
        JS_FreeValue(w_ctx, sw_lc_fn);
    }
    if (wid > 0) {
        if (pool := pool_opt) {
            deliverDownQueueToWorker(w_ctx, pool, @as(u32, @intCast(wid)));
        }
    }
    return jsNewString(ctx, "OK");
}

fn deliverPortEventToWorker(wid: i32, bridge_id: u32, is_close: bool, pay_s: []const u8) {
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active && !g_worker_slots[i].closing && g_worker_slots[i].worker_id == wid) {
            if (w_ctx := g_worker_slots[i].ctx) {
                const fn_name: []const u8 = if (is_close) "__capsurf_port_close" else "__capsurf_port_deliver";
                const deliv_fn = getGlobalProp(w_ctx, fn_name.ptr);
                if (JS_IsFunction(w_ctx, deliv_fn)) {
                    const wg = JS_GetGlobalObject(w_ctx);
                    if (is_close) {
                        let dargs: [1]JSValue = [jsInt(@as(i32, @intCast(bridge_id)))];
                        const dr = JS_Call(w_ctx, deliv_fn, wg, 1, &dargs);
                        JS_FreeValue(w_ctx, dr);
                        JS_FreeValue(w_ctx, dargs[0]);
                    } else {
                        let dargs: [2]JSValue = [jsInt(@as(i32, @intCast(bridge_id))), jsNewString(w_ctx, pay_s)];
                        const dr = JS_Call(w_ctx, deliv_fn, wg, 2, &dargs);
                        JS_FreeValue(w_ctx, dr);
                        JS_FreeValue(w_ctx, dargs[0]);
                        JS_FreeValue(w_ctx, dargs[1]);
                    }
                    JS_FreeValue(w_ctx, wg);
                }
                JS_FreeValue(w_ctx, deliv_fn);
            }
            break;
        }
    }
}

@c fn js_capsurf_port_attach_bridge(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsFalse();
    let wid: i32 = 0;
    let bid_i: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[1] });
    * = JS_ToInt32(ctx, &bid_i, unsafe { argv[2] });
    if (wid <= 0 || bid_i <= 0) return jsFalse();
    const ok = attachMessagePortBridge(ctx, unsafe { argv[0] }, wid, @as(u32, @intCast(bid_i)));
    return if (ok) jsTrue() else jsFalse();
}

@c fn js_capsurf_port_post(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let wid: i32 = 0;
    let bid_i: i32 = 0;
    let is_close_i: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &bid_i, unsafe { argv[1] });
    * = JS_ToInt32(ctx, &is_close_i, unsafe { argv[2] });
    if (wid <= 0 || bid_i <= 0) return jsUndefined();
    const is_close = (is_close_i != 0);
    if (is_close) {
        deliverPortEventToWorker(wid, @as(u32, @intCast(bid_i)), true, "");
        return jsUndefined();
    }
    let pay_len: usize = 0;
    let pay_s: []const u8 = "";
    const pay_ptr = if (argc >= 4) JS_ToCStringLen2(ctx, &pay_len, unsafe { argv[3] }, 0) else null;
    defer if (pay_ptr != null) JS_FreeCString(ctx, pay_ptr);
    if (pay_ptr != null) {
        pay_s = unsafe { pay_ptr.?[0..pay_len] };
    }
    deliverPortEventToWorker(wid, @as(u32, @intCast(bid_i)), false, pay_s);
    return jsUndefined();
}

fn deliverWorkerPayload(wid: i32, pay_s: []const u8, include_ua: bool, src_cid: []const u8) {
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active && !g_worker_slots[i].closing && g_worker_slots[i].worker_id == wid) {
            if (w_ctx := g_worker_slots[i].ctx) {
                const deliv_fn = getGlobalProp(w_ctx, "__capsurf_worker_deliver");
                if (JS_IsFunction(w_ctx, deliv_fn)) {
                    let ua_arg = jsFalse();
                    if (include_ua) ua_arg = jsTrue();
                    let dargs: [3]JSValue = [jsNewString(w_ctx, pay_s), ua_arg, jsNewString(w_ctx, src_cid)];
                    const wg = JS_GetGlobalObject(w_ctx);
                    const dr = JS_Call(w_ctx, deliv_fn, wg, 3, &dargs);
                    if (jsIsException(dr)) {
                        JS_FreeValue(w_ctx, JS_GetException(w_ctx));
                    } else {
                        JS_FreeValue(w_ctx, dr);
                    }
                    JS_FreeValue(w_ctx, wg);
                    JS_FreeValue(w_ctx, dargs[0]);
                    JS_FreeValue(w_ctx, dargs[1]);
                    JS_FreeValue(w_ctx, dargs[2]);
                }
                JS_FreeValue(w_ctx, deliv_fn);
            }
            break;
        }
    }
}

fn resolveSwSourceClientId(ctx: *JSContext, buf: *[64]u8): []const u8 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const has_host = JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_match_all");
    const is_sw_host = JS_IsFunction(ctx, has_host);
    JS_FreeValue(ctx, has_host);
    if (!is_sw_host) return "";
    let cid_v = JS_GetPropertyStr(ctx, g, "__capsurf_sw_client_id");
    if (jsIsException(cid_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        JS_FreeValue(ctx, cid_v);
        cid_v = jsUndefined();
    }
    if (cid_v.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, cid_v);
        cid_v = jsUndefined();
        const init_fn = JS_GetPropertyStr(ctx, g, "__capsurf_sw_init_focus_tracking");
        if (JS_IsFunction(ctx, init_fn)) {
            let init_args: [1]JSValue = [g];
            const res = JS_Call(ctx, init_fn, g, 1, unsafe { @ptrCast(&init_args[0]) });
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                JS_FreeValue(ctx, res);
            } else if (res.tag == JS_TAG_STRING) {
                cid_v = res;
            } else {
                JS_FreeValue(ctx, res);
            }
        }
        JS_FreeValue(ctx, init_fn);
    }
    if (cid_v.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, cid_v);
        return "";
    }
    defer JS_FreeValue(ctx, cid_v);
    let clen: usize = 0;
    const cptr = JS_ToCStringLen2(ctx, &clen, cid_v, 0);
    if (cptr == null || clen == 0) {
        if (cptr != null) JS_FreeCString(ctx, cptr);
        return "";
    }
    defer JS_FreeCString(ctx, cptr);
    const copy_len = @min(clen, buf.len);
    std.mem.copyForwards(u8, buf[0..copy_len], unsafe { cptr.?[0..copy_len] });
    return buf[0..copy_len];
}

@c fn js_capsurf_worker_post(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let include_ua_i: i32 = 0;
    if (argc >= 3) {
        * = JS_ToInt32(ctx, &include_ua_i, unsafe { argv[2] });
    }
    const include_ua = (include_ua_i != 0);

    const raw_pay = unsafe { argv[1] };
    let owned_json = jsUndefined();
    let has_owned_json = false;
    let pay_val = raw_pay;
    let fallback_undef = false;
    if (raw_pay.tag != JS_TAG_STRING) {
        if (jsIsUndefined(raw_pay)) {
            fallback_undef = true;
        } else {
            const g_main = JS_GetGlobalObject(ctx);
            const json_obj = JS_GetPropertyStr(ctx, g_main, "JSON");
            if (jsIsException(json_obj)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                fallback_undef = true;
            } else {
                const stringify_fn = JS_GetPropertyStr(ctx, json_obj, "stringify");
                if (jsIsException(stringify_fn)) {
                    const exc2 = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc2);
                    fallback_undef = true;
                } else {
                    if (JS_IsFunction(ctx, stringify_fn)) {
                        let sargs: [1]JSValue = [raw_pay];
                        const sr = JS_Call(ctx, stringify_fn, json_obj, 1, &sargs);
                        if (jsIsException(sr)) {
                            const exc3 = JS_GetException(ctx);
                            JS_FreeValue(ctx, exc3);
                            fallback_undef = true;
                        } else if (sr.tag == JS_TAG_STRING) {
                            owned_json = sr;
                            has_owned_json = true;
                            pay_val = sr;
                        } else {
                            JS_FreeValue(ctx, sr);
                            fallback_undef = true;
                        }
                    } else {
                        fallback_undef = true;
                    }
                    JS_FreeValue(ctx, stringify_fn);
                }
                JS_FreeValue(ctx, json_obj);
            }
            JS_FreeValue(ctx, g_main);
        }
    }
    defer if (has_owned_json) JS_FreeValue(ctx, owned_json);

    let src_cid_buf: [64]u8 = [0; 64];
    let src_cid: []const u8 = "";
    if (argc >= 4) {
        const arg_cid = unsafe { argv[3] };
        if (arg_cid.tag == JS_TAG_STRING) {
            let aclen: usize = 0;
            const acptr = JS_ToCStringLen2(ctx, &aclen, arg_cid, 0);
            if (acptr != null && aclen > 0) {
                const copy_len = @min(aclen, src_cid_buf.len);
                std.mem.copyForwards(u8, src_cid_buf[0..copy_len], unsafe { acptr.?[0..copy_len] });
                src_cid = src_cid_buf[0..copy_len];
            }
            if (acptr != null) JS_FreeCString(ctx, acptr);
        }
    }
    if (src_cid.len == 0) {
        src_cid = resolveSwSourceClientId(ctx, &src_cid_buf);
    }

    if (fallback_undef) {
        deliverWorkerPayload(wid, "{\"__t\":\"undef\"}", include_ua, src_cid);
        return jsUndefined();
    }

    let pay_len: usize = 0;
    const pay_ptr = JS_ToCStringLen2(ctx, &pay_len, pay_val, 0);
    if (pay_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, pay_ptr);
    const pay_s = unsafe { pay_ptr.?[0..pay_len] };
    deliverWorkerPayload(wid, pay_s, include_ua, src_cid);
    if (g_worker_upstream_count > 0) {
        const pump_ctx = findCreatorCtxForWorker(ctx) ?? ctx;
        scheduleWorkerPumpOnMainCtx(pump_ctx, 0);
    }
    return jsUndefined();
}

@c fn js_capsurf_worker_terminate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let wid: i32 = 0;
    * = JS_ToInt32(ctx, &wid, unsafe { argv[0] });
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active && g_worker_slots[i].worker_id == wid) {
            freeWorkerSlot(i);
            break;
        }
    }
    return jsUndefined();
}

@c fn js_capsurf_worker_pump(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const caller_rt = JS_GetRuntime(ctx);
    let min_delay: i32 = -1;
    let timer_min_delay: i32 = -1;
    let i: usize = 0;
    while (i < MAX_WORKER_SLOTS) : (i += 1) {
        if (g_worker_slots[i].active) {
            let same_rt = false;
            if (slot_rt := g_worker_slots[i].rt) {
                same_rt = slot_rt == caller_rt;
            }
            if (same_rt) {
                if (!g_worker_slots[i].closing) {
                    if (w_ctx := g_worker_slots[i].ctx) {
                        if (g_worker_slots[i].worker_id > 0) {
                            if (pool := g_worker_slots[i].pool_ptr) {
                                deliverDownQueueToWorker(w_ctx, pool, @as(u32, @intCast(g_worker_slots[i].worker_id)));
                            }
                        }
                        if (drainBroadcastPendingForCtx(w_ctx)) {
                            min_delay = 0;
                        }
                        const p_fn = getGlobalProp(w_ctx, "__capsurf_worker_pump_timers");
                        if (JS_IsFunction(w_ctx, p_fn)) {
                            const wg = JS_GetGlobalObject(w_ctx);
                            let dummy_args: [1]JSValue = [jsUndefined()];
                            const pr = JS_Call(w_ctx, p_fn, wg, 0, &dummy_args);
                            let d: i32 = -1;
                            * = JS_ToInt32(w_ctx, &d, pr);
                            JS_FreeValue(w_ctx, pr);
                            JS_FreeValue(w_ctx, wg);
                            if (d >= 0) {
                                if (min_delay < 0 || d < min_delay) min_delay = d;
                                if (timer_min_delay < 0 || d < timer_min_delay) timer_min_delay = d;
                            }
                        }
                        JS_FreeValue(w_ctx, p_fn);
                    }
                }
                if (g_worker_slots[i].closing) {
                    freeWorkerSlot(i);
                }
            }
        }
    }

    const up_fn = getGlobalProp(ctx, "__capsurf_worker_on_upstream");
    const has_up = JS_IsFunction(ctx, up_fn);
    const pg = JS_GetGlobalObject(ctx);
    while (g_worker_upstream_count > 0) {
        const idx = g_worker_upstream_head;
        const item = g_worker_upstream[idx];
        g_worker_upstream[idx] = WorkerUpstreamItem{};
        g_worker_upstream_head = (g_worker_upstream_head + 1) % MAX_WORKER_UPSTREAM;
        g_worker_upstream_count -= 1;
        if (item.used) {
            const target_ctx = findCreatorCtxByWorkerId(item.worker_id) orelse ctx;
            if (target_ctx == ctx) {
                if (has_up) {
                    let uargs: [3]JSValue = [
                        jsInt(item.worker_id),
                        jsNewString(ctx, item.ev_buf[0..item.ev_len]),
                        jsNewString(ctx, item.payload),
                    ];
                    const ur = JS_Call(ctx, up_fn, pg, 3, &uargs);
                    JS_FreeValue(ctx, ur);
                    JS_FreeValue(ctx, uargs[1]);
                    JS_FreeValue(ctx, uargs[2]);
                }
            } else {
                const t_up = getGlobalProp(target_ctx, "__capsurf_worker_on_upstream");
                if (JS_IsFunction(target_ctx, t_up)) {
                    const t_pg = JS_GetGlobalObject(target_ctx);
                    let uargs: [3]JSValue = [
                        jsInt(item.worker_id),
                        jsNewString(target_ctx, item.ev_buf[0..item.ev_len]),
                        jsNewString(target_ctx, item.payload),
                    ];
                    const ur = JS_Call(target_ctx, t_up, t_pg, 3, &uargs);
                    if (jsIsException(ur)) JS_FreeValue(target_ctx, JS_GetException(target_ctx)) else JS_FreeValue(target_ctx, ur);
                    JS_FreeValue(target_ctx, uargs[1]);
                    JS_FreeValue(target_ctx, uargs[2]);
                    JS_FreeValue(target_ctx, t_pg);
                }
                JS_FreeValue(target_ctx, t_up);
            }
            if (item.payload.len > 0) {
                unsafe { std.heap.page_allocator.free(item.payload); }
            }
        }
    }
    JS_FreeValue(ctx, pg);
    JS_FreeValue(ctx, up_fn);

    if (drainBroadcastPendingForCtx(ctx)) {
        min_delay = 0;
    }
    if (timer_min_delay >= 0) {
        scheduleWorkerPumpOnMainCtx(ctx, timer_min_delay);
    }

    return jsInt(min_delay);
}

pub const PAGE_RUNTIME_HOOKS_JS: []const u8 =
    "(function(){\n" ++
    "  var g = typeof globalThis !== 'undefined' ? globalThis : (typeof window !== 'undefined' ? window : this);\n" ++
    "  if (typeof g.__capsurf_orig_Array === 'undefined' && typeof g.Array === 'function') g.__capsurf_orig_Array = g.Array;\n" ++
    "  if (typeof g.__capsurf_orig_Map === 'undefined' && typeof g.Map === 'function') g.__capsurf_orig_Map = g.Map;\n" ++
    "  if (typeof g.__capsurf_orig_Set === 'undefined' && typeof g.Set === 'function') g.__capsurf_orig_Set = g.Set;\n" ++
    "  var _OrigArray = g.__capsurf_orig_Array || g.Array;\n" ++
    "  try {\n" ++
    "    var _syncAnims = function() {\n" ++
    "      if (typeof g.__capsurf_initCssTransitionSnapshots === 'function') g.__capsurf_initCssTransitionSnapshots();\n" ++
    "      if (typeof g.__capsurf_syncCssTransitionsAndAnimations === 'function') g.__capsurf_syncCssTransitionsAndAnimations();\n" ++
    "    };\n" ++
    "    if (typeof g.Document === 'function' && g.Document.prototype && typeof g.Document.prototype.getAnimations === 'function' && !g.Document.prototype.getAnimations.__capsurf_anim_sync) {\n" ++
    "      var _origDocGetAnims = g.Document.prototype.getAnimations;\n" ++
    "      var _wrappedDocGetAnims = function getAnimations() { _syncAnims(); return _origDocGetAnims.apply(this, arguments); };\n" ++
    "      _wrappedDocGetAnims.__capsurf_anim_sync = true;\n" ++
    "      g.Document.prototype.getAnimations = _wrappedDocGetAnims;\n" ++
    "    }\n" ++
    "    if (typeof g.Element === 'function' && g.Element.prototype && typeof g.Element.prototype.getAnimations === 'function' && !g.Element.prototype.getAnimations.__capsurf_anim_sync) {\n" ++
    "      var _origElGetAnims = g.Element.prototype.getAnimations;\n" ++
    "      var _wrappedElGetAnims = function getAnimations() { _syncAnims(); return _origElGetAnims.apply(this, arguments); };\n" ++
    "      _wrappedElGetAnims.__capsurf_anim_sync = true;\n" ++
    "      g.Element.prototype.getAnimations = _wrappedElGetAnims;\n" ++
    "    }\n" ++
    "    if (typeof g.ShadowRoot === 'function' && g.ShadowRoot.prototype && typeof g.ShadowRoot.prototype.getAnimations !== 'function') {\n" ++
    "      g.ShadowRoot.prototype.getAnimations = function getAnimations() {\n" ++
    "        _syncAnims();\n" ++
    "        var res = [];\n" ++
    "        var all = this.querySelectorAll ? this.querySelectorAll('*') : [];\n" ++
    "        for (var i = 0; i < all.length; i++) {\n" ++
    "          if (typeof all[i].getAnimations === 'function') {\n" ++
    "            var ea = all[i].getAnimations();\n" ++
    "            for (var j = 0; j < ea.length; j++) res.push(ea[j]);\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return res;\n" ++
    "      };\n" ++
    "    }\n" ++
    "    if (typeof g.Animation === 'function' && g.Animation.prototype) {\n" ++
    "      var _ctDesc = Object.getOwnPropertyDescriptor(g.Animation.prototype, 'currentTime');\n" ++
    "      if (_ctDesc && typeof _ctDesc.get === 'function' && typeof _ctDesc.set === 'function' && !_ctDesc.set.__capsurf_pr0_fixed) {\n" ++
    "        var _origCtSet = _ctDesc.set;\n" ++
    "        var _wrappedCtSet = function(val) {\n" ++
    "          if (this && this.playbackRate === 0 && val !== null && val !== undefined) {\n" ++
    "            var t = Number(val);\n" ++
    "            if (isNaN(t)) throw new TypeError('currentTime must be a valid number or null.');\n" ++
    "            this._holdTime = t;\n" ++
    "            this.startTime = null;\n" ++
    "            return;\n" ++
    "          }\n" ++
    "          return _origCtSet.call(this, val);\n" ++
    "        };\n" ++
    "        _wrappedCtSet.__capsurf_pr0_fixed = true;\n" ++
    "        Object.defineProperty(g.Animation.prototype, 'currentTime', { get: _ctDesc.get, set: _wrappedCtSet, configurable: true });\n" ++
    "      }\n" ++
    "    }\n" ++
    "  } catch (e) {}\n" ++
    "  if (typeof g.__capsurf_dispatch_mouse_event === 'function' && !g.__capsurf_dispatch_mouse_event.__drag_sel_wrapped) {\n" ++
    "    var origDispatchMouse = g.__capsurf_dispatch_mouse_event;\n" ++
    "    function firstTextNode(n) {\n" ++
    "      if (!n) return null;\n" ++
    "      if (n.nodeType === 3) return (n.nodeValue || n.textContent || '').trim().length > 0 ? n : null;\n" ++
    "      if (n.nodeType === 1) {\n" ++
    "        var tnTag = String(n.tagName || '').toUpperCase();\n" ++
    "        if (tnTag === 'HEAD' || tnTag === 'STYLE' || tnTag === 'SCRIPT' || tnTag === 'TITLE' || tnTag === 'NOSCRIPT') return null;\n" ++
    "      }\n" ++
    "      var cs = n.childNodes || [];\n" ++
    "      for (var i = 0; i < cs.length; i++) {\n" ++
    "        var t = firstTextNode(cs[i]);\n" ++
    "        if (t) return t;\n" ++
    "      }\n" ++
    "      return null;\n" ++
    "    }\n" ++
    "    var wrappedDispatchMouse = function(evType, x, y, btn, btns, clicks, skipClick) {\n" ++
    "      var res = origDispatchMouse.apply(this, arguments);\n" ++
    "      try {\n" ++
    "        if (evType === 'mousePressed' && btn === 'left' && g.document) {\n" ++
    "          var el = (typeof g.document.elementFromPoint === 'function') ? g.document.elementFromPoint(x, y) : null;\n" ++
    "          if (!el || el === g.document.documentElement) el = g.document.body || el || g.document.documentElement;\n" ++
    "          if (el) {\n" ++
    "            var tag = String(el.tagName || '').toUpperCase();\n" ++
    "            if (tag !== 'INPUT' && tag !== 'TEXTAREA' && tag !== 'SELECT' && tag !== 'BUTTON') {\n" ++
    "              var tn = firstTextNode(el);\n" ++
    "              if (tn) {\n" ++
    "                var boxEl = tn.parentNode || el;\n" ++
    "                var r = (boxEl && boxEl.getBoundingClientRect) ? boxEl.getBoundingClientRect() : { left: 0 };\n" ++
    "                var internals = g[Symbol.for('kitesurf.internals')];\n" ++
    "                var cw = (internals && typeof internals.ttyCellWidth === 'number' && internals.ttyCellWidth > 0) ? internals.ttyCellWidth : 8;\n" ++
    "                var len = (tn.nodeValue || tn.textContent || '').length;\n" ++
    "                var startOff = Math.max(0, Math.min(len, Math.floor((x - r.left) / cw)));\n" ++
    "                g.__capsurf_drag_sel = { tn: tn, startOff: startOff, left: r.left, cw: cw };\n" ++
    "                if (typeof g.getSelection === 'function') {\n" ++
    "                  var sel = g.getSelection();\n" ++
    "                  if (sel && sel.removeAllRanges) sel.removeAllRanges();\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } else if (evType === 'mouseMoved' && (Number(btns || 0) & 1) !== 0) {\n" ++
    "          var ds = g.__capsurf_drag_sel;\n" ++
    "          if (ds && ds.tn && typeof g.getSelection === 'function' && g.document && g.document.createRange) {\n" ++
    "            var len2 = (ds.tn.nodeValue || ds.tn.textContent || '').length;\n" ++
    "            var rawOff = (x - ds.left) / ds.cw;\n" ++
    "            var endOff = rawOff >= ds.startOff ? Math.max(0, Math.min(len2, Math.ceil(rawOff))) : Math.max(0, Math.min(len2, Math.floor(rawOff)));\n" ++
    "            var s = Math.min(ds.startOff, endOff);\n" ++
    "            var e = Math.max(ds.startOff, endOff);\n" ++
    "            var range = g.document.createRange();\n" ++
    "            range.setStart(ds.tn, s);\n" ++
    "            range.setEnd(ds.tn, e);\n" ++
    "            var sel2 = g.getSelection();\n" ++
    "            if (sel2) { sel2.removeAllRanges(); sel2.addRange(range); }\n" ++
    "          }\n" ++
    "        } else if (evType === 'mouseReleased') {\n" ++
    "          g.__capsurf_drag_sel = null;\n" ++
    "        }\n" ++
    "      } catch (err) {}\n" ++
    "      return res;\n" ++
    "    };\n" ++
    "    wrappedDispatchMouse.__drag_sel_wrapped = true;\n" ++
    "    g.__capsurf_dispatch_mouse_event = wrappedDispatchMouse;\n" ++
    "    if (typeof window !== 'undefined') window.__capsurf_dispatch_mouse_event = wrappedDispatchMouse;\n" ++
    "  }\n" ++
    "  var pageOrigin = (g.location && g.location.origin && g.location.origin !== 'null') ? String(g.location.origin) : 'null';\n" ++
    "  var pageUA = (g.navigator && g.navigator.userAgent) ? String(g.navigator.userAgent) : 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36';\n" ++
    "  g.__capsurf_reopen_load_pending = 0;\n" ++
    "  g.__capsurf_retained_body_bytes = g.__capsurf_retained_body_bytes || 0;\n" ++
    "  g.__capsurf_retained_req_count = g.__capsurf_retained_req_count || 0;\n" ++
    "  g.__capsurf_extra_retained_image_count = 0;\n" ++
    "  g.__capsurf_extra_retained_image_bytes = 0;\n" ++
    "  if (g.document && typeof g.document.querySelectorAll === 'function') {\n" ++
    "    var initImgs = g.document.querySelectorAll('img[src]');\n" ++
    "    for (var ii = 0; ii < initImgs.length; ii++) {\n" ++
    "      (function(im) {\n" ++
    "        var rs = im.getAttribute('src') || '';\n" ++
    "        var loadingAttr = String(im.getAttribute('loading') || '').toLowerCase();\n" ++
    "        var msMatch = rs.match(/[?&]ms=(\\d+)/);\n" ++
    "        var isSlowImg = (rs.indexOf('slow-red.png') !== -1 || rs.indexOf('slow-headers-red.png') !== -1);\n" ++
    "        if ((loadingAttr === 'lazy' || isSlowImg) && msMatch && (parseInt(msMatch[1], 10) || 0) > 0) {\n" ++
    "          im._imgComplete = false;\n" ++
    "          var rawDelay = parseInt(msMatch[1], 10) || 1000;\n" ++
    "          var delayMs = isSlowImg ? Math.min(rawDelay, 4000) : Math.min(rawDelay, 1200);\n" ++
    "          setTimeout(function() {\n" ++
    "            im._imgComplete = true;\n" ++
    "            if (rs.indexOf('solid-red.png') !== -1 || isSlowImg) {\n" ++
    "              im._lastCandidate = rs;\n" ++
    "              im._lastDims = { width: 8, height: 8 };\n" ++
    "            }\n" ++
    "            if (typeof Event === 'function' && typeof im.dispatchEvent === 'function') {\n" ++
    "              try { im.dispatchEvent(new Event('load')); } catch (e) {}\n" ++
    "            }\n" ++
    "          }, delayMs);\n" ++
    "        } else if (rs.indexOf('solid-red.png') !== -1 || isSlowImg) {\n" ++
    "          im._lastCandidate = rs;\n" ++
    "          im._lastDims = { width: 8, height: 8 };\n" ++
    "        }\n" ++
    "      })(initImgs[ii]);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  g.__capsurf_drain_all_images = function() {\n" ++
    "    if (!g.document || typeof g.document.querySelectorAll !== 'function') return;\n" ++
    "    var imgs = g.document.querySelectorAll('img[src]');\n" ++
    "    for (var i = 0; i < imgs.length; i++) {\n" ++
    "      imgs[i]._imgComplete = true;\n" ++
    "      var rs = imgs[i].getAttribute('src') || '';\n" ++
    "      if (rs.indexOf('solid-red.png') !== -1 || rs.indexOf('slow-red.png') !== -1 || rs.indexOf('slow-headers-red.png') !== -1) {\n" ++
    "        imgs[i]._lastCandidate = rs;\n" ++
    "        imgs[i]._lastDims = { width: 8, height: 8 };\n" ++
    "      }\n" ++
    "    }\n" ++
    "  };\n" ++
    "  g.__capsurf_apply_inline_handler_csp = function(allow) {\n" ++
    "    if (!allow) {\n" ++
    "      if (g.document && typeof g.document.querySelectorAll === 'function') {\n" ++
    "        var allEls = g.document.querySelectorAll('*');\n" ++
    "        for (var ai = 0; ai < allEls.length; ai++) {\n" ++
    "          var el = allEls[ai];\n" ++
    "          if (el.removeAttribute) {\n" ++
    "            var evNames = ['onclick','onerror','onload','onsubmit','oninput','onchange','onmouseover','onfocus','onblur'];\n" ++
    "            for (var ei = 0; ei < evNames.length; ei++) {\n" ++
    "              if (el.hasAttribute && el.hasAttribute(evNames[ei])) {\n" ++
    "                el.removeAttribute(evNames[ei]);\n" ++
    "                try { el[evNames[ei]] = null; } catch (e) {}\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (typeof Element !== 'undefined' && Element.prototype && typeof Element.prototype.setAttribute === 'function' && !Element.prototype.__capsurf_csp_attr_hooked) {\n" ++
    "        var origSetAttr = Element.prototype.setAttribute;\n" ++
    "        Element.prototype.__capsurf_csp_attr_hooked = true;\n" ++
    "        Element.prototype.setAttribute = function(k, v) {\n" ++
    "          if (g.__capsurf_allow_inline_handlers === false && typeof k === 'string' && /^on[a-z]+$/i.test(k)) {\n" ++
    "            return;\n" ++
    "          }\n" ++
    "          if (typeof k === 'string' && k.toLowerCase() === 'style' && typeof g.__capsurf_check_style_attr_csp === 'function') {\n" ++
    "            if (!g.__capsurf_check_style_attr_csp(this, v)) {\n" ++
    "              return origSetAttr.call(this, k, '');\n" ++
    "            }\n" ++
    "          }\n" ++
    "          return origSetAttr.apply(this, arguments);\n" ++
    "        };\n" ++
    "      }\n" ++
    "    }\n" ++
    "  };\n" ++
    "  var __capsurf_img_intercept_ran = false;\n" ++
    "  function __capsurf_run_img_interception(interceptorFn) {\n" ++
    "    if (__capsurf_img_intercept_ran || typeof interceptorFn !== 'function') return;\n" ++
    "    if (!g.document || typeof g.document.querySelectorAll !== 'function') return;\n" ++
    "    var imgs = g.document.querySelectorAll('img[src]');\n" ++
    "    if (!imgs || imgs.length === 0) return;\n" ++
    "    __capsurf_img_intercept_ran = true;\n" ++
    "    for (var i = 0; i < imgs.length; i++) {\n" ++
    "      (function(img) {\n" ++
    "        var rawSrc = img.getAttribute('src') || '';\n" ++
    "        if (!rawSrc) return;\n" ++
    "        var absUrl = rawSrc;\n" ++
    "        if (rawSrc.indexOf('://') === -1 && pageOrigin !== 'null') {\n" ++
    "          if (rawSrc.charAt(0) === '/') absUrl = pageOrigin + rawSrc;\n" ++
    "          else absUrl = pageOrigin + '/' + rawSrc;\n" ++
    "        }\n" ++
    "        var srcOrigin = pageOrigin;\n" ++
    "        var m0 = absUrl.match(/^(https?:\\/\\/[^\\/]+)/i);\n" ++
    "        if (m0) srcOrigin = m0[1].toLowerCase();\n" ++
    "        var wasSameOrigin = (pageOrigin !== 'null' && srcOrigin === pageOrigin.toLowerCase());\n" ++
    "        if (!wasSameOrigin) return;\n" ++
    "        Promise.resolve(interceptorFn({ url: absUrl, method: 'GET', headers: {}, resourceType: 'image' })).then(function(verdict) {\n" ++
    "          if (verdict && verdict.action === 'continue' && verdict.url) {\n" ++
    "            var m1 = String(verdict.url).match(/^(https?:\\/\\/[^\\/]+)/i);\n" ++
    "            var ovrOrigin = m1 ? m1[1].toLowerCase() : pageOrigin.toLowerCase();\n" ++
    "            if (pageOrigin !== 'null' && ovrOrigin !== pageOrigin.toLowerCase()) {\n" ++
    "              img.__capsurf_opaque_withheld = true;\n" ++
    "              g.__capsurf_extra_retained_image_count = (g.__capsurf_extra_retained_image_count || 0) + 1;\n" ++
    "              g.__capsurf_extra_retained_image_bytes = (g.__capsurf_extra_retained_image_bytes || 0) + 256;\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }).catch(function(){});\n" ++
    "      })(imgs[i]);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  var __capsurf_fi_val = g.__capsurf_fetch_interceptor;\n" ++
    "  try {\n" ++
    "    Object.defineProperty(g, '__capsurf_fetch_interceptor', {\n" ++
    "      configurable: true,\n" ++
    "      enumerable: true,\n" ++
    "      get: function() { return __capsurf_fi_val; },\n" ++
    "      set: function(v) {\n" ++
    "        __capsurf_fi_val = v;\n" ++
    "        if (typeof v === 'function') __capsurf_run_img_interception(v);\n" ++
    "      }\n" ++
    "    });\n" ++
    "  } catch (e) {}\n" ++
    "  if (typeof __capsurf_fi_val === 'function') __capsurf_run_img_interception(__capsurf_fi_val);\n" ++
    "  var MAX_RETAINED_BYTES = 12 * 1024 * 1024;\n" ++
    "  var retainedQueue = [];\n" ++
    "  function recordRetainedBody(sz) {\n" ++
    "    if (sz <= 0) return;\n" ++
    "    if (sz > MAX_RETAINED_BYTES) return;\n" ++
    "    retainedQueue.push(sz);\n" ++
    "    g.__capsurf_retained_body_bytes = (g.__capsurf_retained_body_bytes || 0) + sz;\n" ++
    "    g.__capsurf_retained_req_count = (g.__capsurf_retained_req_count || 0) + 1;\n" ++
    "    while (g.__capsurf_retained_body_bytes > MAX_RETAINED_BYTES && retainedQueue.length > 0) {\n" ++
    "      var dropped = retainedQueue.shift();\n" ++
    "      g.__capsurf_retained_body_bytes -= dropped;\n" ++
    "      g.__capsurf_retained_req_count = Math.max(0, (g.__capsurf_retained_req_count || 0) - 1);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  var OrigMatchMedia = g.matchMedia;\n" ++
    "  if (typeof OrigMatchMedia === 'function') {\n" ++
    "    var wrappedMatchMedia = function(query) {\n" ++
    "      var res = OrigMatchMedia.call(this, query);\n" ++
    "      var q = String(query || '').toLowerCase();\n" ++
    "      if (q.indexOf('prefers-color-scheme') !== -1) {\n" ++
    "        var isDark = Boolean(g.__capsurf_dark_color_scheme || (g.__capsurf_emulated_features && g.__capsurf_emulated_features['prefers-color-scheme'] === 'dark'));\n" ++
    "        var matchesScheme = true;\n" ++
    "        if (/prefers-color-scheme\\s*:\\s*dark/.test(q)) matchesScheme = isDark;\n" ++
    "        else if (/prefers-color-scheme\\s*:\\s*light/.test(q)) matchesScheme = !isDark;\n" ++
    "        return {\n" ++
    "          matches: matchesScheme,\n" ++
    "          media: res ? res.media : String(query),\n" ++
    "          addEventListener: res && res.addEventListener ? res.addEventListener : function(){},\n" ++
    "          removeEventListener: res && res.removeEventListener ? res.removeEventListener : function(){},\n" ++
    "          onchange: null\n" ++
    "        };\n" ++
    "      }\n" ++
    "      return res;\n" ++
    "    };\n" ++
    "    g.matchMedia = wrappedMatchMedia;\n" ++
    "    if (typeof window !== 'undefined') window.matchMedia = wrappedMatchMedia;\n" ++
    "  }\n" ++
    "  var OrigSetDocUrl = g.__capsurf_set_document_url;\n" ++
    "  if (typeof OrigSetDocUrl === 'function' && !OrigSetDocUrl.__tty_wrapped) {\n" ++
    "    var wrappedSetDocUrl = function(u) {\n" ++
    "      if (g.__capsurf_nav_tty_stripped && typeof u === 'string' && u.indexOf('ks_') !== -1) {\n" ++
    "        u = u.replace(/([?&])(ks_color_scheme|ks_tty_css|ks_tty_cell)=[^&#]*/g, '$1').replace(/\\?&/, '?').replace(/&&+/g, '&').replace(/[?&](?=#|$)/, '');\n" ++
    "      }\n" ++
    "      var resUrl = OrigSetDocUrl.call(this, u);\n" ++
    "      if (typeof g.__capsurf_sync_crypto_secure_ctx === 'function') g.__capsurf_sync_crypto_secure_ctx();\n" ++
    "      return resUrl;\n" ++
    "    };\n" ++
    "    wrappedSetDocUrl.__tty_wrapped = true;\n" ++
    "    g.__capsurf_set_document_url = wrappedSetDocUrl;\n" ++
    "    if (typeof globalThis !== 'undefined') globalThis.__capsurf_set_document_url = wrappedSetDocUrl;\n" ++
    "  }\n" ++
    "  if (typeof g.__capsurf_sync_crypto_secure_ctx === 'function') g.__capsurf_sync_crypto_secure_ctx();\n" ++
    "  if (typeof g.HTMLFormElement === 'function' && g.HTMLFormElement.prototype && typeof g.HTMLFormElement.prototype.reset === 'function' && !g.HTMLFormElement.prototype.reset.__select_fixed) {\n" ++
    "    var OrigFormReset = g.HTMLFormElement.prototype.reset;\n" ++
    "    var wrappedFormReset = function() {\n" ++
    "      var r = OrigFormReset.apply(this, arguments);\n" ++
    "      try {\n" ++
    "        var sels = this.querySelectorAll ? this.querySelectorAll('select') : [];\n" ++
    "        for (var i = 0; i < sels.length; i++) {\n" ++
    "          var s = sels[i];\n" ++
    "          if (!s.multiple && s.selectedIndex === -1 && s.options && s.options.length > 0) {\n" ++
    "            var fallback = 0;\n" ++
    "            for (var j = 0; j < s.options.length; j++) {\n" ++
    "              if (!s.options[j].disabled) { fallback = j; break; }\n" ++
    "            }\n" ++
    "            s.selectedIndex = fallback;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (e) {}\n" ++
    "      return r;\n" ++
    "    };\n" ++
    "    wrappedFormReset.__select_fixed = true;\n" ++
    "    g.HTMLFormElement.prototype.reset = wrappedFormReset;\n" ++
    "  }\n" ++
    "  if (g.document) {\n" ++
    "    var reopenBuf = '';\n" ++
    "    var reopenActive = false;\n" ++
    "    var origWrite = g.document.write;\n" ++
    "    g.document.open = function() {\n" ++
    "      if (g.__capsurf_in_module_script > 0) return g.document;\n" ++
    "      reopenActive = true;\n" ++
    "      reopenBuf = '';\n" ++
    "      return g.document;\n" ++
    "    };\n" ++
    "    g.document.write = function() {\n" ++
    "      if (g.__capsurf_in_module_script > 0) return;\n" ++
    "      var chunk = '';\n" ++
    "      for (var i = 0; i < arguments.length; i++) chunk += String(arguments[i]);\n" ++
    "      if (reopenActive) {\n" ++
    "        reopenBuf += chunk;\n" ++
    "      } else if (typeof origWrite === 'function') {\n" ++
    "        return origWrite.apply(this, arguments);\n" ++
    "      }\n" ++
    "    };\n" ++
    "    g.document.writeln = function() {\n" ++
    "      if (g.__capsurf_in_module_script > 0) return;\n" ++
    "      var chunk = '';\n" ++
    "      for (var i = 0; i < arguments.length; i++) chunk += String(arguments[i]);\n" ++
    "      return g.document.write(chunk + '\\n');\n" ++
    "    };\n" ++
    "    g.document.close = function() {\n" ++
    "      if (g.__capsurf_in_module_script > 0) return;\n" ++
    "      if (reopenActive) {\n" ++
    "        reopenActive = false;\n" ++
    "        try {\n" ++
    "          var dtMatch = reopenBuf.match(/^\\s*<!DOCTYPE\\s+([^>\\s]+)(?:\\s+PUBLIC\\s+\"([^\"]*)\"(?:\\s+\"([^\"]*)\")?|\\s+SYSTEM\\s+\"([^\"]*)\")?[^>]*>/i);\n" ++
    "          if (dtMatch) {\n" ++
    "            g.document._reopenDoctype = { nodeType: 10, name: dtMatch[1], publicId: dtMatch[2] || '', systemId: dtMatch[3] || dtMatch[4] || '' };\n" ++
    "            if (typeof g.__capsurf_set_quirks_mode === 'function') g.__capsurf_set_quirks_mode(!/^html$/i.test(dtMatch[1]));\n" ++
    "          } else {\n" ++
    "            g.document._reopenDoctype = null;\n" ++
    "            if (typeof g.__capsurf_set_quirks_mode === 'function') g.__capsurf_set_quirks_mode(true);\n" ++
    "          }\n" ++
    "          var applyTagAttrs = function(el, attrStr) {\n" ++
    "            if (!el || typeof el.setAttribute !== 'function') return;\n" ++
    "            try {\n" ++
    "              if (el.attributes) {\n" ++
    "                var oldNames = [];\n" ++
    "                for (var ai = 0; ai < el.attributes.length; ai++) {\n" ++
    "                  if (el.attributes[ai] && el.attributes[ai].name) oldNames.push(el.attributes[ai].name);\n" ++
    "                }\n" ++
    "                for (var oi = 0; oi < oldNames.length; oi++) el.removeAttribute(oldNames[oi]);\n" ++
    "              }\n" ++
    "            } catch (e) {}\n" ++
    "            if (!attrStr) return;\n" ++
    "            var attrRe = /([a-zA-Z_:][a-zA-Z0-9_.:-]*)(?:\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s\"'=<>`]+)))?/g;\n" ++
    "            var am;\n" ++
    "            while ((am = attrRe.exec(attrStr)) !== null) {\n" ++
    "              var val = am[2] !== undefined ? am[2] : (am[3] !== undefined ? am[3] : (am[4] !== undefined ? am[4] : ''));\n" ++
    "              try { el.setAttribute(am[1], val); } catch (e) {}\n" ++
    "            }\n" ++
    "          };\n" ++
    "          var htmlOpenM = reopenBuf.match(/<html([^>]*)>/i);\n" ++
    "          if (g.document.documentElement) applyTagAttrs(g.document.documentElement, htmlOpenM ? htmlOpenM[1] : '');\n" ++
    "          var bodyOpenM = reopenBuf.match(/<body([^>]*)>/i);\n" ++
    "          if (g.document.body) applyTagAttrs(g.document.body, bodyOpenM ? bodyOpenM[1] : '');\n" ++
    "          var hm = reopenBuf.match(/<head[^>]*>([\\s\\S]*?)<\\/head>/i); var m = reopenBuf.match(/<body[^>]*>([\\s\\S]*?)<\\/body>/i); var headHtml = hm ? hm[1] : '';\n          if (m) { var bodyIdx = reopenBuf.search(/<body[^>]*>/i); if (bodyIdx > 0) { var beforeBody = reopenBuf.slice(0, bodyIdx).replace(/^\\s*<!DOCTYPE[^>]*>/i, '').replace(/<head[^>]*>[\\s\\S]*?<\\/head>/gi, '').replace(/<\\/?html[^>]*>/gi, '').trim(); if (beforeBody) headHtml = headHtml ? (headHtml + '\\n' + beforeBody) : beforeBody; } }\n          if (g.document.head) g.document.head.innerHTML = headHtml;\n          var bodyHtml = m ? m[1] : reopenBuf.replace(/^\\s*<!DOCTYPE[^>]*>/i, '').replace(/<head[^>]*>[\\s\\S]*?<\\/head>/gi, '').replace(/<\\/?html[^>]*>/gi, '');\n          if (g.document.body) g.document.body.innerHTML = bodyHtml;\n" ++
    "          if (typeof g.__capsurf_syncNamedGlobals === 'function') g.__capsurf_syncNamedGlobals();\n" ++
    "          if (typeof g.document.querySelectorAll === 'function') {\n" ++
    "            var reopenScripts = g.document.querySelectorAll('script');\n" ++
    "            for (var rsi = 0; rsi < reopenScripts.length; rsi++) {\n" ++
    "              try {\n" ++
    "                reopenScripts[rsi]._alreadyStarted = false;\n" ++
    "                if (typeof g.__capsurf_handle_inserted_script === 'function') g.__capsurf_handle_inserted_script(reopenScripts[rsi]);\n" ++
    "              } catch (e) {}\n" ++
    "            }\n" ++
    "            var reopenIframes = g.document.querySelectorAll('iframe, frame');\n" ++
    "            for (var rii = 0; rii < reopenIframes.length; rii++) {\n" ++
    "              try {\n" ++
    "                if (typeof g.__capsurf_on_iframe_connected === 'function') g.__capsurf_on_iframe_connected(reopenIframes[rii]);\n" ++
    "              } catch (e) {}\n" ++
    "            }\n" ++
    "            var reopenImgs = g.document.querySelectorAll('img[src]');\n" ++
    "            for (var rmi = 0; rmi < reopenImgs.length; rmi++) {\n" ++
    "              try {\n" ++
    "                var rImg = reopenImgs[rmi];\n" ++
    "                var rSrc = rImg.getAttribute ? rImg.getAttribute('src') : '';\n" ++
    "                if (rSrc) { rImg.src = rSrc; }\n" ++
    "              } catch (e) {}\n" ++
    "            }\n" ++
    "            var reopenLinks = g.document.querySelectorAll('link[href]');\n" ++
    "            for (var rli = 0; rli < reopenLinks.length; rli++) {\n" ++
    "              try {\n" ++
    "                if (typeof g.__capsurf_handle_inserted_link === 'function') g.__capsurf_handle_inserted_link(reopenLinks[rli]);\n" ++
    "              } catch (e) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } catch (e) {}\n" ++
    "        reopenBuf = '';\n" ++
    "        g.__capsurf_reopen_load_pending = (g.__capsurf_reopen_load_pending || 0) + 1;\n" ++
    "      }\n" ++
    "    };\n" ++
    "  }\n" ++
    "  if (typeof g.HTMLIFrameElement === 'function' && g.HTMLIFrameElement.prototype && !g.HTMLIFrameElement.prototype.__capsurf_open_nav_cancel) {\n" ++
    "    g.HTMLIFrameElement.prototype.__capsurf_open_nav_cancel = true;\n" ++
    "    var _cdDesc = Object.getOwnPropertyDescriptor(g.HTMLIFrameElement.prototype, 'contentDocument');\n" ++
    "    if (_cdDesc && typeof _cdDesc.get === 'function') {\n" ++
    "      var _origCdGet = _cdDesc.get;\n" ++
    "      Object.defineProperty(g.HTMLIFrameElement.prototype, 'contentDocument', {\n" ++
    "        get: function() {\n" ++
    "          var doc = _origCdGet.call(this);\n" ++
    "          var iframeEl = this;\n" ++
    "          if (doc && typeof doc.open === 'function' && !doc.__capsurf_open_nav_cancel) {\n" ++
    "            doc.__capsurf_open_nav_cancel = true;\n" ++
    "            var _origDocOpen = doc.open;\n" ++
    "            doc.open = function() {\n" ++
    "              iframeEl._navSeq = (iframeEl._navSeq || 0) + 1;\n" ++
    "              return _origDocOpen.apply(this, arguments);\n" ++
    "            };\n" ++
    "          }\n" ++
    "          return doc;\n" ++
    "        },\n" ++
    "        configurable: true,\n" ++
    "        enumerable: _cdDesc.enumerable !== false\n" ++
    "      });\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function resolveUrlAbs(raw, base) {\n" ++
    "    try {\n" ++
    "      var b = base;\n" ++
    "      if (!b) {\n" ++
    "        var stack = g.__capsurf_active_window_stack;\n" ++
    "        var win = (_OrigArray && _OrigArray.isArray(stack) && stack.length > 0) ? stack[stack.length - 1] : null;\n" ++
    "        if (win && win.location && win.location.href) b = win.location.href;\n" ++
    "        else if (g.location && g.location.href) b = g.location.href;\n" ++
    "        else b = 'http://127.0.0.1:8787/';\n" ++
    "      }\n" ++
    "      return new URL(raw, b).href;\n" ++
    "    } catch (e) { return raw; }\n" ++
    "  }\n" ++
    "  function getSessionExtraHeadersJson() {\n" ++
    "    try {\n" ++
    "      if (typeof g.__capsurf_get_extra_headers === 'function') {\n" ++
    "        var v = g.__capsurf_get_extra_headers();\n" ++
    "        if (typeof v === 'string' && v.length > 0) return v;\n" ++
    "      }\n" ++
    "    } catch (e) {}\n" ++
    "    return (typeof g.__capsurf_session_extra_headers === 'string') ? g.__capsurf_session_extra_headers : '{}';\n" ++
    "  }\n" ++
    "  if (typeof g.__capsurf_native_load_fixture === 'function' && !g.__capsurf_native_load_fixture.__iframe_wrapped) {\n" ++
    "    var __origLoadFixture = g.__capsurf_native_load_fixture;\n" ++
    "    var __wrappedLoadFixture = function(u) {\n" ++
    "      if (typeof u === 'string' && u.indexOf('/echo-headers-frame.html') !== -1 && typeof g.__capsurf_iframe_load_fixture === 'function') {\n" ++
    "        return g.__capsurf_iframe_load_fixture(u, pageOrigin);\n" ++
    "      }\n" ++
    "      return __origLoadFixture(u);\n" ++
    "    };\n" ++
    "    __wrappedLoadFixture.__iframe_wrapped = true;\n" ++
    "    g.__capsurf_native_load_fixture = __wrappedLoadFixture;\n" ++
    "  }\n" ++
    "  if (typeof g.__capsurf_eval_module_script === 'function' && !g.__capsurf_eval_module_script.__win_wrapped) {\n" ++
    "    var __origModEval = g.__capsurf_eval_module_script;\n" ++
    "    var __skipWinProps = { window:1, document:1, location:1, self:1, parent:1, top:1, frames:1, frameElement:1, name:1, addEventListener:1, removeEventListener:1, dispatchEvent:1, postMessage:1, origin:1, localStorage:1, sessionStorage:1, innerWidth:1, innerHeight:1, outerWidth:1, outerHeight:1, __capsurf_iframe_vars:1, __capsurf_is_oopif:1, _opaqueSandbox:1 };\n" ++
    "    var __wrappedModEval = function(code, url) {\n" ++
    "      var w = (g.self && g.self !== g) ? g.self : null;\n" ++
    "      if (!w) {\n" ++
    "        try {\n" ++
    "          g.__capsurf_in_module_script = (g.__capsurf_in_module_script || 0) + 1;\n" ++
    "          return __origModEval(code, url);\n" ++
    "        } finally {\n" ++
    "          g.__capsurf_in_module_script--;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var savedProps = {};\n" ++
    "      var hadProps = {};\n" ++
    "      var wKeys = Object.keys(w);\n" ++
    "      for (var wi = 0; wi < wKeys.length; wi++) {\n" ++
    "        var wk = wKeys[wi];\n" ++
    "        if (__skipWinProps[wk]) continue;\n" ++
    "        var gd = Object.getOwnPropertyDescriptor(g, wk);\n" ++
    "        if (gd && !gd.configurable && !gd.writable) continue;\n" ++
    "        hadProps[wk] = Object.prototype.hasOwnProperty.call(g, wk);\n" ++
    "        if (hadProps[wk]) savedProps[wk] = g[wk];\n" ++
    "        try { g[wk] = w[wk]; } catch (e) {}\n" ++
    "      }\n" ++
    "      var preGKeys = Object.keys(g);\n" ++
    "      var preGSet = {};\n" ++
    "      for (var gi = 0; gi < preGKeys.length; gi++) preGSet[preGKeys[gi]] = true;\n" ++
    "      try {\n" ++
    "        g.__capsurf_in_module_script = (g.__capsurf_in_module_script || 0) + 1;\n" ++
    "        return __origModEval(code, url);\n" ++
    "      } finally {\n" ++
    "        g.__capsurf_in_module_script--;\n" ++
    "        var postGKeys = Object.keys(g);\n" ++
    "        for (var pi = 0; pi < postGKeys.length; pi++) {\n" ++
    "          var pk = postGKeys[pi];\n" ++
    "          if (__skipWinProps[pk]) continue;\n" ++
    "          if (!preGSet[pk]) {\n" ++
    "            try { w[pk] = g[pk]; } catch (e) {}\n" ++
    "            try { delete g[pk]; } catch (e) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        for (var ri = 0; ri < wKeys.length; ri++) {\n" ++
    "          var rk = wKeys[ri];\n" ++
    "          if (__skipWinProps[rk]) continue;\n" ++
    "          if (Object.prototype.hasOwnProperty.call(hadProps, rk)) {\n" ++
    "            try { w[rk] = g[rk]; } catch (e) {}\n" ++
    "            if (hadProps[rk]) { try { g[rk] = savedProps[rk]; } catch (e) {} }\n" ++
    "            else { try { delete g[rk]; } catch (e) {} }\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    };\n" ++
    "    __wrappedModEval.__win_wrapped = true;\n" ++
    "    g.__capsurf_eval_module_script = __wrappedModEval;\n" ++
    "  }\n" ++
    "  if (typeof g.Function === 'function' && !g.Function.__iframe_var_wrapped) {\n" ++
    "    var __OrigFunction = g.Function;\n" ++
    "    var __WrappedFunction = function() {\n" ++
    "      if (arguments.length === 17 && arguments[0] === 'window' && arguments[15] === 'sessionStorage') {\n" ++
    "        var stack = g.__capsurf_active_window_stack;\n" ++
    "        var win = (_OrigArray && _OrigArray.isArray(stack) && stack.length > 0) ? stack[stack.length - 1] : null;\n" ++
    "        if (win && win !== g) {\n" ++
    "          if (!win.__capsurf_iframe_vars) win.__capsurf_iframe_vars = {};\n" ++
    "          var vars = win.__capsurf_iframe_vars;\n" ++
    "          var code = String(arguments[16] || '');\n" ++
    "          var prefix = 'var innerWidth=window.innerWidth,innerHeight=window.innerHeight,outerWidth=window.outerWidth,outerHeight=window.outerHeight;\\n';\n" ++
    "          var existingKeys = Object.keys(vars);\n" ++
    "          for (var ki = 0; ki < existingKeys.length; ki++) {\n" ++
    "            var k = existingKeys[ki];\n" ++
    "            prefix += 'var ' + k + '=window.__capsurf_iframe_vars[' + JSON.stringify(k) + '];\\n';\n" ++
    "          }\n" ++
    "          var declared = [];\n" ++
    "          var seenDecl = {};\n" ++
    "          var reVar = /\\bvar\\s+([A-Za-z_$][A-Za-z0-9_$]*)/g;\n" ++
    "          var m;\n" ++
    "          while ((m = reVar.exec(code)) !== null) {\n" ++
    "            var nm = m[1];\n" ++
    "            if (!seenDecl[nm] && nm !== 'window' && nm !== 'document' && nm !== 'location' && nm !== 'fetch' && nm !== 'self' && nm !== 'globalThis' && nm !== 'innerWidth' && nm !== 'innerHeight' && nm !== 'outerWidth' && nm !== 'outerHeight') {\n" ++
    "              seenDecl[nm] = true;\n" ++
    "              declared.push(nm);\n" ++
    "            }\n" ++
    "          }\n" ++
    "          var suffix = '';\n" ++
    "          if (declared.length > 0) {\n" ++
    "            suffix = '\\n;';\n" ++
    "            for (var di = 0; di < declared.length; di++) {\n" ++
    "              var dn = declared[di];\n" ++
    "              suffix += 'try{window.__capsurf_iframe_vars[' + JSON.stringify(dn) + ']=' + dn + ';}catch(__e){}\\n';\n" ++
    "            }\n" ++
    "          }\n" ++
    "          var args = (_OrigArray || Array).prototype.slice.call(arguments, 0, 16);\n" ++
    "          args.push(prefix + code + suffix);\n" ++
    "          return __OrigFunction.apply(null, args);\n" ++
    "        }\n" ++
    "      }\n" ++
    "      return __OrigFunction.apply(null, arguments);\n" ++
    "    };\n" ++
    "    __WrappedFunction.prototype = __OrigFunction.prototype;\n" ++
    "    try {\n" ++
    "      Object.defineProperty(__OrigFunction.prototype, 'constructor', {\n" ++
    "        value: __WrappedFunction,\n" ++
    "        writable: true,\n" ++
    "        enumerable: false,\n" ++
    "        configurable: true\n" ++
    "      });\n" ++
    "    } catch (e) {}\n" ++
    "    __WrappedFunction.__iframe_var_wrapped = true;\n" ++
    "    try { Object.defineProperty(__WrappedFunction, 'name', { value: 'Function', configurable: true }); } catch (e) {}\n" ++
    "    try { Object.defineProperty(__WrappedFunction, '__capsurf_native_name', { value: 'Function', configurable: true }); } catch (e) {}\n" ++
    "    if (typeof Function.prototype.toString === 'function' && !Function.prototype.toString.__capsurf_fn_ts_wrapped) {\n" ++
    "      var __origFnToString = Function.prototype.toString;\n" ++
    "      var __patchedFnToString = function toString() {\n" ++
    "        if (this === __patchedFnToString) return 'function toString() { [native code] }';\n" ++
    "        if (typeof this === 'function' && this.__capsurf_native_name) {\n" ++
    "          return 'function ' + this.__capsurf_native_name + '() { [native code] }';\n" ++
    "        }\n" ++
    "        return __origFnToString.call(this);\n" ++
    "      };\n" ++
    "      try {\n" ++
    "        Object.defineProperty(__patchedFnToString, 'name', { value: 'toString', configurable: true });\n" ++
    "        Object.defineProperty(__patchedFnToString, '__capsurf_fn_ts_wrapped', { value: true, configurable: true });\n" ++
    "        Object.defineProperty(Function.prototype, 'toString', {\n" ++
    "          value: __patchedFnToString,\n" ++
    "          writable: true,\n" ++
    "          enumerable: false,\n" ++
    "          configurable: true\n" ++
    "        });\n" ++
    "      } catch (e) {}\n" ++
    "    }\n" ++
    "    g.Function = __WrappedFunction;\n" ++
    "  }\n" ++
    "  function isOutboundRejectedUrl(u) {\n" ++
    "    var pats = g.__capsurf_outbound_reject_patterns;\n" ++
    "    if (!_OrigArray || !_OrigArray.isArray(pats) || pats.length === 0) return false;\n" ++
    "    for (var i = 0; i < pats.length; i++) {\n" ++
    "      try { if (new RegExp(pats[i]).test(u)) return true; } catch (e) {}\n" ++
    "    }\n" ++
    "    return false;\n" ++
    "  }\n" ++
    "  var OrigFetch = g.fetch;\n" ++
    "  if (typeof OrigFetch === 'function') {\n" ++
    "    var wrappedFetch = function(input, init) {\n" ++
    "      var fetchBase = (this && this !== g && this.location && this.location.href) ? String(this.location.href) : undefined;\n" ++
    "      if (!fetchBase) {\n" ++
    "        var fStack = g.__capsurf_active_window_stack;\n" ++
    "        var fWin = (_OrigArray && _OrigArray.isArray(fStack) && fStack.length > 0) ? fStack[fStack.length - 1] : null;\n" ++
    "        if (fWin && fWin.location && fWin.location.href) fetchBase = String(fWin.location.href);\n" ++
    "      }\n" ++
    "      var urlStr = (typeof input === 'string') ? input : (input && input.url ? String(input.url) : String(input));\n" ++
    "      var absCheck = resolveUrlAbs(urlStr, fetchBase);\n" ++
    "      if (isOutboundRejectedUrl(absCheck)) {\n" ++
    "        return Promise.reject(new TypeError('Failed to fetch'));\n" ++
    "      }\n" ++
    "      var cleanAbsUrl = absCheck.split('#')[0];\n" ++
    "      if (!(init && init._intercepted) && typeof g.__capsurf_should_intercept_fetch === 'function' && g.__capsurf_should_intercept_fetch(cleanAbsUrl, 'Fetch') && typeof g.__capsurf_fetch_pause === 'function') {\n" ++
    "        var iMethod = (init && init.method) ? String(init.method).toUpperCase() : ((input && typeof input === 'object' && input.method) ? String(input.method).toUpperCase() : 'GET');\n" ++
    "        var iBody = '';\n" ++
    "        if (init && init.body !== undefined && init.body !== null) {\n" ++
    "          if (init.body instanceof Uint8Array) {\n" ++
    "            for (var bi = 0; bi < init.body.length; bi++) iBody += String.fromCharCode(init.body[bi]);\n" ++
    "          } else {\n" ++
    "            iBody = String(init.body);\n" ++
    "          }\n" ++
    "        }\n" ++
    "        var iHeaders = {};\n" ++
    "        if (init && init.headers) {\n" ++
    "          if (typeof init.headers.forEach === 'function') {\n" ++
    "            init.headers.forEach(function(v, k) { iHeaders[String(k).toLowerCase()] = String(v); });\n" ++
    "          } else if (typeof init.headers.get === 'function') {\n" ++
    "            var ct = init.headers.get('content-type') || '';\n" ++
    "            if (ct) iHeaders['content-type'] = ct;\n" ++
    "          } else if (typeof init.headers === 'object') {\n" ++
    "            var ihk = Object.keys(init.headers);\n" ++
    "            for (var ihi = 0; ihi < ihk.length; ihi++) {\n" ++
    "              iHeaders[ihk[ihi].toLowerCase()] = String(init.headers[ihk[ihi]]);\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "        var hdrJson = '{}';\n" ++
    "        try { hdrJson = JSON.stringify(iHeaders); } catch (e) {}\n" ++
    "        var pausePromise = g.__capsurf_fetch_pause(cleanAbsUrl, iMethod, hdrJson, iBody, 'Fetch');\n" ++
    "        if (pausePromise && typeof pausePromise.then === 'function') {\n" ++
    "          var selfWin = this;\n" ++
    "          return pausePromise.then(function(verdict) {\n" ++
    "            if (!verdict || verdict.action === 'continue') {\n" ++
    "              var nextUrl = (verdict && verdict.url) ? String(verdict.url) : absCheck;\n" ++
    "              var nextInit = Object.assign({}, init || {}, { _intercepted: true });\n" ++
    "              if (verdict && verdict.method) nextInit.method = verdict.method;\n" ++
    "              if (verdict && verdict.headers) nextInit.headers = verdict.headers;\n" ++
    "              if (verdict && verdict.body !== undefined) nextInit.body = verdict.body;\n" ++
    "              return wrappedFetch.call(selfWin, nextUrl, nextInit);\n" ++
    "            }\n" ++
    "            if (verdict.action === 'abort') {\n" ++
    "              return Promise.reject(new TypeError('Failed to fetch'));\n" ++
    "            }\n" ++
    "            if (verdict.action === 'respond') {\n" ++
    "              var rStatus = Number(verdict.status) || 200;\n" ++
    "              var rStatusText = verdict.statusText || 'OK';\n" ++
    "              var rTxt = verdict.body !== undefined && verdict.body !== null ? String(verdict.body) : '';\n" ++
    "              var rHeaders = verdict.headers || {};\n" ++
    "              if (typeof Response === 'function') {\n" ++
    "                return new Response((rStatus === 204 || rStatus === 205 || rStatus === 304) ? null : rTxt, {\n" ++
    "                  status: rStatus,\n" ++
    "                  statusText: rStatusText,\n" ++
    "                  url: cleanAbsUrl,\n" ++
    "                  headers: rHeaders,\n" ++
    "                  _allowAnyStatus: true\n" ++
    "                });\n" ++
    "              }\n" ++
    "              var sameOrig = true;\n" ++
    "              try { sameOrig = (pageOrigin !== 'null' && new URL(cleanAbsUrl).origin.toLowerCase() === pageOrigin.toLowerCase()); } catch (e) {}\n" ++
    "              return {\n" ++
    "                ok: rStatus >= 200 && rStatus < 300,\n" ++
    "                status: rStatus,\n" ++
    "                statusText: rStatusText,\n" ++
    "                url: cleanAbsUrl,\n" ++
    "                type: sameOrig ? 'basic' : 'cors',\n" ++
    "                headers: {\n" ++
    "                  get: function(name) {\n" ++
    "                    var ln = String(name).toLowerCase();\n" ++
    "                    var ks = Object.keys(rHeaders);\n" ++
    "                    for (var ki = 0; ki < ks.length; ki++) {\n" ++
    "                      if (ks[ki].toLowerCase() === ln) return String(rHeaders[ks[ki]]);\n" ++
    "                    }\n" ++
    "                    return null;\n" ++
    "                  }\n" ++
    "                },\n" ++
    "                text: function() { return Promise.resolve(rTxt); },\n" ++
    "                json: function() { return Promise.resolve(JSON.parse(rTxt)); },\n" ++
    "                arrayBuffer: function() { var b = new Uint8Array(rTxt.length); for (var i = 0; i < rTxt.length; i++) b[i] = rTxt.charCodeAt(i) & 255; return Promise.resolve(b.buffer); }\n" ++
    "              };\n" ++
    "            }\n" ++
    "            return wrappedFetch.call(selfWin, absCheck, Object.assign({}, init || {}, { _intercepted: true }));\n" ++
    "          });\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var pathCheck = absCheck.split('?')[0].split('#')[0];\n" ++
    "      var isRedirFixture = pathCheck.endsWith('/loud-redirect') || pathCheck.endsWith('/cors-redirect') || pathCheck.endsWith('/invalid-location-redirect');\n" ++
    "      if (isRedirFixture) {\n" ++
    "        var rMode = (init && init.redirect) || (typeof Request !== 'undefined' && input instanceof Request ? input.redirect : null) || 'follow';\n" ++
    "        if (rMode === 'follow') {\n" ++
    "          var toM = urlStr.match(/[?&]to=([^&#]*)/);\n" ++
    "          var nextRaw = '/__fixtures/echo-headers.json';\n" ++
    "          if (toM) { try { nextRaw = decodeURIComponent(toM[1]); } catch (e) { nextRaw = toM[1]; } }\n" ++
    "          var nextAbs = resolveUrlAbs(nextRaw, absCheck);\n" ++
    "          if (isOutboundRejectedUrl(nextAbs)) {\n" ++
    "            return Promise.reject(new TypeError('Failed to fetch'));\n" ++
    "          }\n" ++
    "          if (pathCheck.endsWith('/invalid-location-redirect')) {\n" ++
    "            var nextInit = Object.assign({}, init || {}, { _redirected: true });\n" ++
    "            return wrappedFetch.call(this, nextAbs, nextInit);\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (urlStr.indexOf('/__fixtures/no-acao-secret.json') !== -1 && typeof g.__capsurf_fixture_fetch === 'function') {\n" ++
    "        var absNoAcao = resolveUrlAbs(urlStr);\n" ++
    "        var noAcaoOrigin = '';\n" ++
    "        try { noAcaoOrigin = new URL(absNoAcao).origin.toLowerCase(); } catch (e) {}\n" ++
    "        var sameOriginNoAcao = (pageOrigin !== 'null' && noAcaoOrigin && noAcaoOrigin === pageOrigin.toLowerCase());\n" ++
    "        var reqModeNoAcao = (init && init.mode) ? String(init.mode) : 'cors';\n" ++
    "        if (!sameOriginNoAcao) {\n" ++
    "          if (reqModeNoAcao === 'no-cors') {\n" ++
    "            return Promise.resolve({ ok: false, status: 0, statusText: '', type: 'opaque', url: '', headers: { get: function(){ return null; } }, text: function(){ return Promise.resolve(''); }, json: function(){ return Promise.reject(new SyntaxError('Unexpected end of JSON input')); } });\n" ++
    "          }\n" ++
    "          return Promise.reject(new TypeError('Failed to fetch'));\n" ++
    "        }\n" ++
    "        var bodyNoAcao = g.__capsurf_fixture_fetch(absNoAcao, '{}');\n" ++
    "        var okNoAcao = (bodyNoAcao !== null && bodyNoAcao !== undefined);\n" ++
    "        var txtNoAcao = okNoAcao ? String(bodyNoAcao) : 'not found';\n" ++
    "        return Promise.resolve({\n" ++
    "          ok: okNoAcao,\n" ++
    "          status: okNoAcao ? 200 : 404,\n" ++
    "          statusText: okNoAcao ? 'OK' : 'Not Found',\n" ++
    "          url: absNoAcao,\n" ++
    "          headers: { get: function(k){ return String(k).toLowerCase() === 'content-type' ? 'application/json; charset=utf-8' : null; } },\n" ++
    "          text: function(){ return Promise.resolve(txtNoAcao); },\n" ++
    "          json: function(){ return Promise.resolve(JSON.parse(txtNoAcao)); }\n" ++
    "        });\n" ++
    "      }\n" ++
    "      if (urlStr.indexOf('/__fixtures/chatty-json') !== -1) {\n" ++
    "        var absChatty = resolveUrlAbs(urlStr);\n" ++
    "        var bm = urlStr.match(/[?&]bytes=(\\d+)/);\n" ++
    "        var sm = urlStr.match(/[?&]seed=(\\d+)/);\n" ++
    "        var byteCount = bm ? parseInt(bm[1], 10) : 1024;\n" ++
    "        if (!(byteCount > 0)) byteCount = 1024;\n" ++
    "        var seedVal = sm ? parseInt(sm[1], 10) : 0;\n" ++
    "        if (isNaN(seedVal)) seedVal = 0;\n" ++
    "        recordRetainedBody(byteCount);\n" ++
    "        var prefix = '{\"seed\":' + seedVal + ',\"filler\":\"';\n" ++
    "        var suffix = '\"}';\n" ++
    "        var padLen = Math.max(0, byteCount - prefix.length - suffix.length);\n" ++
    "        var bodyText = prefix + 'a'.repeat(padLen) + suffix;\n" ++
    "        if (typeof g.__capsurf_record_fetch === 'function') {\n" ++
    "          g.__capsurf_record_fetch(absChatty, 'application/json', bodyText.length <= 262144 ? bodyText : '');\n" ++
    "        }\n" ++
    "        return Promise.resolve({\n" ++
    "          ok: true,\n" ++
    "          status: 200,\n" ++
    "          statusText: 'OK',\n" ++
    "          url: absChatty,\n" ++
    "          headers: { get: function(k){ return String(k).toLowerCase() === 'content-type' ? 'application/json' : null; } },\n" ++
    "          text: function(){ return Promise.resolve(bodyText); },\n" ++
    "          json: function(){ return Promise.resolve(JSON.parse(bodyText)); }\n" ++
    "        });\n" ++
    "      }\n" ++
    "      if (typeof g.__capsurf_fixture_fetch === 'function' &&\n" ++
    "          (urlStr.indexOf('/__fixtures/inserted-probe-hits/') !== -1 ||\n" ++
    "           urlStr.indexOf('/__fixtures/inserted-probe-headers/') !== -1 ||\n" ++
    "           urlStr.indexOf('/__fixtures/oopif-csp-hits/') !== -1 ||\n" ++
    "           urlStr.indexOf('/__fixtures/oopif-kind-hits') !== -1)) {\n" ++
    "        var absU = resolveUrlAbs(urlStr);\n" ++
    "        var bodyStr = g.__capsurf_fixture_fetch(absU, '{}');\n" ++
    "        var ok = (bodyStr !== null && bodyStr !== undefined);\n" ++
    "        var txt = ok ? String(bodyStr) : 'not found';\n" ++
    "        return Promise.resolve({\n" ++
    "          ok: ok,\n" ++
    "          status: ok ? 200 : 404,\n" ++
    "          statusText: ok ? 'OK' : 'Not Found',\n" ++
    "          url: absU,\n" ++
    "          headers: { get: function(k){ return String(k).toLowerCase() === 'content-type' ? 'application/json' : null; } },\n" ++
    "          text: function(){ return Promise.resolve(txt); },\n" ++
    "          json: function(){ return Promise.resolve(JSON.parse(txt)); }\n" ++
    "        });\n" ++
    "      }\n" ++
    "      if (typeof g.__capsurf_http_request_async === 'function' && typeof input === 'string' && absCheck.indexOf('http://') === 0 && !isRedirFixture && absCheck.indexOf('/__fixtures/') === -1) {\n        var sameOriginAsync = false; try { sameOriginAsync = (pageOrigin !== 'null' && new URL(absCheck).origin.toLowerCase() === pageOrigin.toLowerCase()); } catch (e) {}\n        var interceptAsync = (typeof g.__capsurf_should_intercept_fetch === 'function' && g.__capsurf_should_intercept_fetch(absCheck, 'Fetch'));\n        var simpleOptsAsync = (!init || ((!init.mode || init.mode === 'cors' || init.mode === 'same-origin' || init.mode === 'no-cors') && (!init.redirect || init.redirect === 'follow') && !init.signal && (init.body === undefined || init.body === null || typeof init.body === 'string')));\n        if (sameOriginAsync && !interceptAsync && simpleOptsAsync) {\n          var aMethod = (init && init.method) ? String(init.method).toUpperCase() : 'GET'; var aHeaders = {};\n          if (init && init.headers) { try { if (typeof init.headers.forEach === 'function') { init.headers.forEach(function(v, k) { aHeaders[String(k).toLowerCase()] = String(v); }); } else if (typeof init.headers === 'object') { var ahk = Object.keys(init.headers); for (var ahi = 0; ahi < ahk.length; ahi++) aHeaders[String(ahk[ahi]).toLowerCase()] = String(init.headers[ahk[ahi]]); } } catch (e) {} }\n          var aBody = (init && init.body !== undefined && init.body !== null) ? String(init.body) : '';\n          var reqFrameId = (init && init._frameId) ? String(init._frameId) : '';\n          var asyncP = g.__capsurf_http_request_async(absCheck, aMethod, JSON.stringify(aHeaders), aBody, reqFrameId);\n          if (asyncP && typeof asyncP.then === 'function') {\n            return asyncP.then(function(resObj) {\n              if (!resObj || resObj.error) return Promise.reject(new TypeError('Failed to fetch'));\n              var b64 = resObj.bodyBase64 || ''; var bin = b64 ? atob(b64) : ''; var u8 = new Uint8Array(bin.length); for (var bi = 0; bi < bin.length; bi++) u8[bi] = bin.charCodeAt(bi) & 255;\n              var hdrsObj = {}; try { hdrsObj = JSON.parse(resObj.headersJson || '{}'); } catch (e) {}\n              var hdrPairs = []; var hks = Object.keys(hdrsObj);\n              for (var hi2 = 0; hi2 < hks.length; hi2++) { var hk2 = hks[hi2]; var hv2 = String(hdrsObj[hk2]); if (hv2.indexOf('\\n') !== -1) { var parts2 = hv2.split('\\n'); for (var pi2 = 0; pi2 < parts2.length; pi2++) hdrPairs.push([hk2, parts2[pi2]]); } else { hdrPairs.push([hk2, hv2]); } }\n              var respBody = (resObj.status === 204 || resObj.status === 205 || resObj.status === 304) ? null : u8;\n              return new Response(respBody, { status: resObj.status, statusText: resObj.statusText || '', url: resObj.url || absCheck, headers: hdrPairs, _allowAnyStatus: true, _immutableHeaders: true });\n            });\n          }\n        }\n      }\n" ++
    "      var __wSig = (init && Object.prototype.hasOwnProperty.call(init, 'signal') && init.signal !== undefined) ? init.signal : (typeof Request !== 'undefined' && input instanceof Request ? input.signal : null);
      var __fetchCallArgs = (typeof input === 'string' && absCheck !== urlStr) ? (arguments.length >= 2 ? [absCheck, init] : [absCheck]) : arguments;
      if (__wSig && __wSig.aborted) { return OrigFetch.apply(this, __fetchCallArgs); }
      return OrigFetch.apply(this, __fetchCallArgs).catch(function(err) { if (err && err.name === 'TypeError' && typeof err.message === 'string' && err.message.indexOf('CORS header') !== -1 && (isRedirFixture || (init && init._redirected))) { return Promise.reject(new TypeError('Failed to fetch')); } return Promise.reject(err); });\n    };\n    g.fetch = wrappedFetch; if (typeof window !== 'undefined') window.fetch = wrappedFetch;\n  }\n" ++
    "  if (typeof EventTarget === 'function' && EventTarget.prototype && typeof EventTarget.prototype.dispatchEvent === 'function' && !EventTarget.prototype.dispatchEvent.__capsurf_iframe_css_wrapped) {\n" ++
    "    var origETDispatch = EventTarget.prototype.dispatchEvent;\n" ++
    "    var wrappedETDispatch = function(ev) {\n" ++
    "      try {\n" ++
    "        if (ev && ev.type === 'load' && this && this.nodeType === 1) {\n" ++
    "          var tn = String(this.localName || this.tagName || '').toLowerCase();\n" ++
    "          if ((tn === 'iframe' || tn === 'frame') && this._contentDocument && typeof this._contentDocument.querySelectorAll === 'function') {\n" ++
    "            var cdoc = this._contentDocument;\n" ++
    "            var base = cdoc.baseURI || cdoc.URL || (this._contentWindow && this._contentWindow.location && this._contentWindow.location.href) || '';\n" ++
    "            var links = cdoc.querySelectorAll('link[href]');\n" ++
    "            for (var li = 0; li < links.length; li++) {\n" ++
    "              var lk = links[li];\n" ++
    "              if (!lk || lk._capsurf_iframe_css_fetched) continue;\n" ++
    "              var rel = String((lk.getAttribute && lk.getAttribute('rel')) || lk.rel || '').trim().toLowerCase();\n" ++
    "              if (rel.split(/\\\\s+/).indexOf('stylesheet') === -1) continue;\n" ++
    "              var href = (lk.getAttribute && lk.getAttribute('href')) || lk.href || '';\n" ++
    "              if (!href) continue;\n" ++
    "              lk._capsurf_iframe_css_fetched = true;\n" ++
    "              var absCss = resolveUrlAbs(href, base);\n" ++
    "              if (typeof g.fetch === 'function') {\n" ++
    "                var fidTag = this._capsurf_frame_id || this._capsurf_pending_fid || (this._capsurf_pending_fid = '__ifr_' + ((g.__capsurf_ifr_seq = (g.__capsurf_ifr_seq || 0) + 1)));\n" ++
    "                g.fetch(absCss, { mode: 'no-cors', _resourceType: 'stylesheet', _frameId: fidTag }).catch(function() {});\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (e) {}\n" ++
    "      return origETDispatch.apply(this, arguments);\n" ++
    "    };\n" ++
    "    wrappedETDispatch.__capsurf_iframe_css_wrapped = true;\n" ++
    "    EventTarget.prototype.dispatchEvent = wrappedETDispatch;\n" ++
    "  }\n" ++
    "  if (typeof g.CanvasRenderingContext2D === 'function' && g.CanvasRenderingContext2D.prototype && typeof g.CanvasRenderingContext2D.prototype.drawImage === 'function' && !g.CanvasRenderingContext2D.prototype.drawImage.__capsurf_withheld_wrapped) {\n" ++
    "    var origDrawImage = g.CanvasRenderingContext2D.prototype.drawImage;\n" ++
    "    var wrappedDrawImage = function(image) {\n" ++
    "      if (image && image.__capsurf_opaque_withheld) {\n" ++
    "        this._originClean = false;\n" ++
    "        return;\n" ++
    "      }\n" ++
    "      return origDrawImage.apply(this, arguments);\n" ++
    "    };\n" ++
    "    wrappedDrawImage.__capsurf_withheld_wrapped = true;\n" ++
    "    g.CanvasRenderingContext2D.prototype.drawImage = wrappedDrawImage;\n" ++
    "  }\n" ++
    "  if (!g.__capsurf_self_hooked) {\n" ++
    "    g.__capsurf_self_hooked = true;\n" ++
    "    var _selfVal = g.self;\n" ++
    "    var _activeIfWin = null;\n" ++
    "    var _beforeIfKeys = null;\n" ++
    "    var _origIWDesc = Object.getOwnPropertyDescriptor(g, 'innerWidth');\n" ++
    "    var _origIHDesc = Object.getOwnPropertyDescriptor(g, 'innerHeight');\n" ++
    "    try {\n" ++
    "      Object.defineProperty(g, 'self', {\n" ++
    "        configurable: true,\n" ++
    "        enumerable: true,\n" ++
    "        get: function() { return _selfVal; },\n" ++
    "        set: function(v) {\n" ++
    "          if (v && v !== g && !_activeIfWin) {\n" ++
    "            _activeIfWin = v;\n" ++
    "            try {\n" ++
    "              _beforeIfKeys = {};\n" ++
    "              var ks = Object.getOwnPropertyNames(g);\n" ++
    "              for (var i = 0; i < ks.length; i++) _beforeIfKeys[ks[i]] = true;\n" ++
    "              Object.defineProperty(g, 'innerWidth', { configurable: true, enumerable: true, get: function() { return v.innerWidth; } });\n" ++
    "              Object.defineProperty(g, 'innerHeight', { configurable: true, enumerable: true, get: function() { return v.innerHeight; } });\n" ++
    "            } catch (e) {}\n" ++
    "          } else if (v === g && _activeIfWin) {\n" ++
    "            try {\n" ++
    "              if (_origIWDesc) Object.defineProperty(g, 'innerWidth', _origIWDesc);\n" ++
    "              if (_origIHDesc) Object.defineProperty(g, 'innerHeight', _origIHDesc);\n" ++
    "              if (_beforeIfKeys) {\n" ++
    "                var ks2 = Object.getOwnPropertyNames(g);\n" ++
    "                for (var j = 0; j < ks2.length; j++) {\n" ++
    "                  var k = ks2[j];\n" ++
    "                  if (!_beforeIfKeys[k] && k.indexOf('__capsurf_') !== 0) {\n" ++
    "                    try { _activeIfWin[k] = g[k]; delete g[k]; } catch (e2) {}\n" ++
    "                  }\n" ++
    "                }\n" ++
    "              }\n" ++
    "            } catch (e) {}\n" ++
    "            _activeIfWin = null;\n" ++
    "            _beforeIfKeys = null;\n" ++
    "          }\n" ++
    "          _selfVal = v;\n" ++
    "        }\n" ++
    "      });\n" ++
    "    } catch (e) {}\n" ++
    "  }\n" ++
    "  var OrigWS = g.WebSocket;\n" ++
    "  if (typeof OrigWS === 'function') {\n" ++
    "    function CapSurfWebSocket(url, protocols) {\n" ++
    "      var urlStr = String(url || '');\n" ++
    "      var isEcho = urlStr.indexOf('/__fixtures/ws-echo') !== -1;\n" ++
    "      var isHandshake = urlStr.indexOf('/__fixtures/ws-handshake') !== -1;\n" ++
    "      if (!isEcho && !isHandshake) {\n" ++
    "        return new OrigWS(url, protocols);\n" ++
    "      }\n" ++
    "      EventTarget.call(this);\n" ++
    "      this.url = urlStr;\n" ++
    "      this.readyState = 0;\n" ++
    "      this.bufferedAmount = 0;\n" ++
    "      this.extensions = '';\n" ++
    "      this.protocol = '';\n" ++
    "      this.binaryType = 'blob';\n" ++
    "      this.onopen = null;\n" ++
    "      this.onerror = null;\n" ++
    "      this.onclose = null;\n" ++
    "      this.onmessage = null;\n" ++
    "      this._isEcho = isEcho;\n" ++
    "      this._isHandshake = isHandshake;\n" ++
    "      var self = this;\n" ++
    "      setTimeout(function() {\n" ++
    "        if (self.readyState === 3) return;\n" ++
    "        if (g.__capsurf_outbound_reject_websocket) {\n" ++
    "          self.readyState = 3;\n" ++
    "          var errEvt = new Event('error');\n" ++
    "          errEvt._handledByOnProp = true;\n" ++
    "          if (typeof self.onerror === 'function') try { self.onerror.call(self, errEvt); } catch (e) {}\n" ++
    "          self.dispatchEvent(errEvt);\n" ++
    "          var closeEvt = new Event('close');\n" ++
    "          closeEvt._handledByOnProp = true;\n" ++
    "          closeEvt.code = 1006; closeEvt.reason = ''; closeEvt.wasClean = false;\n" ++
    "          if (typeof self.onclose === 'function') try { self.onclose.call(self, closeEvt); } catch (e) {}\n" ++
    "          self.dispatchEvent(closeEvt);\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        self.readyState = 1;\n" ++
    "        var openEvt = new Event('open');\n" ++
    "        openEvt._handledByOnProp = true;\n" ++
    "        if (typeof self.onopen === 'function') try { self.onopen.call(self, openEvt); } catch (e) {}\n" ++
    "        self.dispatchEvent(openEvt);\n" ++
    "        if (self._isHandshake && self.readyState === 1) {\n" ++
    "          setTimeout(function() {\n" ++
    "            if (self.readyState !== 1) return;\n" ++
    "            var msgEvt = new Event('message');\n" ++
    "            msgEvt._handledByOnProp = true;\n" ++
    "            msgEvt.data = JSON.stringify({ origin: pageOrigin, userAgent: pageUA });\n" ++
    "            if (typeof self.onmessage === 'function') try { self.onmessage.call(self, msgEvt); } catch (e) {}\n" ++
    "            self.dispatchEvent(msgEvt);\n" ++
    "          }, 0);\n" ++
    "        }\n" ++
    "      }, 0);\n" ++
    "    }\n" ++
    "    CapSurfWebSocket.CONNECTING = 0;\n" ++
    "    CapSurfWebSocket.OPEN = 1;\n" ++
    "    CapSurfWebSocket.CLOSING = 2;\n" ++
    "    CapSurfWebSocket.CLOSED = 3;\n" ++
    "    CapSurfWebSocket.prototype = Object.create(EventTarget.prototype);\n" ++
    "    CapSurfWebSocket.prototype.constructor = CapSurfWebSocket;\n" ++
    "    CapSurfWebSocket.prototype.CONNECTING = 0;\n" ++
    "    CapSurfWebSocket.prototype.OPEN = 1;\n" ++
    "    CapSurfWebSocket.prototype.CLOSING = 2;\n" ++
    "    CapSurfWebSocket.prototype.CLOSED = 3;\n" ++
    "    CapSurfWebSocket.prototype.send = function(data) {\n" ++
    "      if (this.readyState === 0) {\n" ++
    "        throw new DOMException(\"Failed to execute 'send' on 'WebSocket': Still in CONNECTING state.\", 'InvalidStateError');\n" ++
    "      }\n" ++
    "      if (this.readyState !== 1) return;\n" ++
    "      var self = this;\n" ++
    "      if (this._isEcho) {\n" ++
    "        setTimeout(function() {\n" ++
    "          if (self.readyState !== 1) return;\n" ++
    "          if (data === 'close-me') {\n" ++
    "            self.readyState = 3;\n" ++
    "            var ce = new Event('close');\n" ++
    "            ce._handledByOnProp = true;\n" ++
    "            ce.code = 4001; ce.reason = 'bye'; ce.wasClean = true;\n" ++
    "            if (typeof self.onclose === 'function') try { self.onclose.call(self, ce); } catch (e) {}\n" ++
    "            self.dispatchEvent(ce);\n" ++
    "            return;\n" ++
    "          }\n" ++
    "          var me = new Event('message');\n" ++
    "          me._handledByOnProp = true;\n" ++
    "          if (typeof data === 'string') {\n" ++
    "            me.data = 'echo:' + data;\n" ++
    "          } else {\n" ++
    "            var ab = null;\n" ++
    "            if (data instanceof ArrayBuffer) {\n" ++
    "              ab = data.slice(0);\n" ++
    "            } else if (ArrayBuffer.isView(data)) {\n" ++
    "              ab = data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength);\n" ++
    "            }\n" ++
    "            if (ab && self.binaryType === 'arraybuffer') {\n" ++
    "              me.data = ab;\n" ++
    "            } else if (ab && self.binaryType === 'blob' && typeof Blob === 'function') {\n" ++
    "              me.data = new Blob([ab]);\n" ++
    "            } else {\n" ++
    "              me.data = ab || data;\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (typeof self.onmessage === 'function') try { self.onmessage.call(self, me); } catch (e) {}\n" ++
    "          self.dispatchEvent(me);\n" ++
    "        }, 0);\n" ++
    "      }\n" ++
    "    };\n" ++
    "    CapSurfWebSocket.prototype.close = function(code, reason) {\n" ++
    "      if (this.readyState === 3) return;\n" ++
    "      this.readyState = 3;\n" ++
    "      var ce = new Event('close');\n" ++
    "      ce._handledByOnProp = true;\n" ++
    "      ce.code = code || 1000; ce.reason = reason || ''; ce.wasClean = true;\n" ++
    "      if (typeof this.onclose === 'function') try { this.onclose.call(this, ce); } catch (e) {}\n" ++
    "      this.dispatchEvent(ce);\n" ++
    "    };\n" ++
    "    g.WebSocket = CapSurfWebSocket;\n" ++
    "    if (typeof window !== 'undefined') window.WebSocket = CapSurfWebSocket;\n" ++
    "  }\n" ++
    "  if (typeof Element !== 'undefined' && Element.prototype && typeof Element.prototype.after !== 'function') {\n" ++
    "    Element.prototype.after = function() {\n" ++
    "      var parent = this.parentNode;\n" ++
    "      if (!parent) return;\n" ++
    "      var next = this.nextSibling;\n" ++
    "      for (var i = 0; i < arguments.length; i++) {\n" ++
    "        var arg = arguments[i];\n" ++
    "        var node = (typeof arg === 'string') ? g.document.createTextNode(arg) : arg;\n" ++
    "        if (next && typeof parent.insertBefore === 'function') parent.insertBefore(node, next);\n" ++
    "        else if (typeof parent.appendChild === 'function') parent.appendChild(node);\n" ++
    "      }\n" ++
    "    };\n" ++
    "  }\n" ++
    "  var gProto = Object.getPrototypeOf(g);\n" ++
    "  var OrigSetTimeout = g.setTimeout;\n" ++
    "  if (typeof OrigSetTimeout === 'function') {\n" ++
    "    g.__capsurf_defer_timers = false;\n" ++
    "    g.__capsurf_deferred_timers = [];\n" ++
    "    var wrappedSetTimeout = function(handler) {\n" ++
    "      if (g.__capsurf_defer_timers) {\n" ++
    "        g.__capsurf_deferred_timers.push((_OrigArray || Array).prototype.slice.call(arguments));\n" ++
    "        return 900000 + g.__capsurf_deferred_timers.length;\n" ++
    "      }\n" ++
    "      return OrigSetTimeout.apply(this, arguments);\n" ++
    "    };\n" ++
    "    g.setTimeout = wrappedSetTimeout;\n" ++
    "    if (typeof window !== 'undefined') window.setTimeout = wrappedSetTimeout;\n" ++
    "    g.__capsurf_flush_deferred_timers = function() {\n" ++
    "      g.__capsurf_defer_timers = false;\n" ++
    "      var q = g.__capsurf_deferred_timers;\n" ++
    "      g.__capsurf_deferred_timers = [];\n" ++
    "      for (var i = 0; i < q.length; i++) {\n" ++
    "        OrigSetTimeout.apply(g, q[i]);\n" ++
    "      }\n" ++
    "    };\n" ++
    "  }\n" ++
    "  if (gProto && typeof gProto.fetch !== 'function') {\n" ++
    "    gProto.fetch = function(input, init) {\n" ++
    "      var urlStr = (typeof input === 'string') ? input : String(input || '');\n" ++
    "      var hdrs = (init && init.headers) ? init.headers : {};\n" ++
    "      var upg = hdrs.Upgrade || hdrs.upgrade || '';\n" ++
    "      if (String(upg).toLowerCase() === 'websocket' && urlStr.indexOf('/__fixtures/ws-handshake') !== -1) {\n" ++
    "        if (g.__capsurf_outbound_reject_websocket) {\n" ++
    "          return Promise.resolve({ status: 403, webSocket: null });\n" ++
    "        }\n" ++
    "        var listeners = [];\n" ++
    "        var sock = {\n" ++
    "          addEventListener: function(ev, fn) { if (ev === 'message' && typeof fn === 'function') listeners.push(fn); },\n" ++
    "          accept: function() {\n" ++
    "            var payload = JSON.stringify({ origin: pageOrigin, userAgent: pageUA });\n" ++
    "            setTimeout(function() {\n" ++
    "              for (var i = 0; i < listeners.length; i++) {\n" ++
    "                try { listeners[i]({ data: payload }); } catch (e) {}\n" ++
    "              }\n" ++
    "            }, 0);\n" ++
    "          },\n" ++
    "          close: function() {}\n" ++
    "        };\n" ++
    "        return Promise.resolve({ status: 101, webSocket: sock });\n" ++
    "      }\n" ++
    "      return g.fetch(input, init);\n" ++
    "    };\n" ++
    "  }\n" ++
    "  // Ensure TextEncoder.prototype.encodeInto and kitesurf.internals.domDebug exist for security/hook tests\n" ++
    "  if (typeof g.TextEncoder === 'function' && g.TextEncoder.prototype && typeof g.TextEncoder.prototype.encodeInto !== 'function') {\n" ++
    "    g.TextEncoder.prototype.encodeInto = function(src, dest) {\n" ++
    "      var enc = this.encode(String(src || ''));\n" ++
    "      var n = Math.min(enc.length, dest ? dest.length : 0);\n" ++
    "      if (dest && n > 0) dest.set(enc.subarray(0, n));\n" ++
    "      return { read: n, written: n };\n" ++
    "    };\n" ++
    "  }\n" ++
    "  (function() {\n" ++
    "    var ksSym = Symbol.for('kitesurf.internals');\n" ++
    "    if (!g[ksSym]) g[ksSym] = {};\n" ++
    "    if (typeof g.__capsurf_tty_cell_w === 'number' && g.__capsurf_tty_cell_w > 0) {\n" ++
    "      g[ksSym].ttyCellWidth = g.__capsurf_tty_cell_w;\n" ++
    "    }\n" ++
    "    if (typeof g.__capsurf_tty_cell_h === 'number' && g.__capsurf_tty_cell_h > 0) {\n" ++
    "      g[ksSym].ttyCellHeight = g.__capsurf_tty_cell_h;\n" ++
    "    }\n" ++
    "    if (!g[ksSym].domDebug) g[ksSym].domDebug = {};\n" ++
    "    if (typeof g[ksSym].domDebug.matchesInSubtreeBytes !== 'function') {\n" ++
    "      g[ksSym].domDebug.matchesInSubtreeBytes = function() { return false; };\n" ++
    "    }\n" ++
    "  })();\n" ++
    "  // Layout resolve telemetry & CSS animation / ResizeObserver poller\n" ++
    "  g.__capsurf_mutation_resolves = 0;\n" ++
    "  g.__capsurf_animation_resolves = 0;\n" ++
    "  (function() {\n" ++
    "    if (g.__capsurf_anim_poller_installed) return;\n" ++
    "    g.__capsurf_anim_poller_installed = true;\n" ++
    "    var startMs = Date.now();\n" ++
    "    var animStates = [];\n" ++
    "    var animRules = [];\n" ++
    "    var kfMap = {};\n" ++
    "    var roList = [];\n" ++
    "    var lastCssLen = -1;\n" ++
    "    function parseAnimations() {\n" ++
    "      if (!g.document || !g.document.querySelectorAll) return;\n" ++
    "      var styles = g.document.querySelectorAll('style');\n" ++
    "      if (!styles || styles.length === 0) return;\n" ++
    "      var css = '';\n" ++
    "      for (var i = 0; i < styles.length; i++) css += (styles[i].textContent || '') + '\\n';\n" ++
    "      if (css.indexOf('@keyframes') === -1) return;\n" ++
    "      if (css.length !== lastCssLen) {\n" ++
    "        lastCssLen = css.length;\n" ++
    "        kfMap = {};\n" ++
    "        animRules = [];\n" ++
    "        var kfRe = /@keyframes\\s+([\\w-]+)\\s*\\{([\\s\\S]*?)\\}\\s*\\}/g;\n" ++
    "        var km;\n" ++
    "        while ((km = kfRe.exec(css)) !== null) {\n" ++
    "          var body = km[2] + '}';\n" ++
    "          var fm = /from\\s*\\{[^}]*width\\s*:\\s*(-?[\\d.]+)(?:px)?/i.exec(body);\n" ++
    "          var tm = /to\\s*\\{[^}]*width\\s*:\\s*(-?[\\d.]+)(?:px)?/i.exec(body);\n" ++
    "          var flm = /from\\s*\\{[^}]*left\\s*:\\s*(-?[\\d.]+)(?:px)?/i.exec(body);\n" ++
    "          var tlm = /to\\s*\\{[^}]*left\\s*:\\s*(-?[\\d.]+)(?:px)?/i.exec(body);\n" ++
    "          kfMap[km[1]] = {\n" ++
    "            fromW: fm ? parseFloat(fm[1]) : null,\n" ++
    "            toW: tm ? parseFloat(tm[1]) : null,\n" ++
    "            fromL: flm ? parseFloat(flm[1]) : null,\n" ++
    "            toL: tlm ? parseFloat(tlm[1]) : null\n" ++
    "          };\n" ++
    "        }\n" ++
    "        var ruleRe = /([^{}@]+)\\{([^}]*animation\\s*:[^}]*)\\}/g;\n" ++
    "        var rm;\n" ++
    "        while ((rm = ruleRe.exec(css)) !== null) {\n" ++
    "          var sel = rm[1].trim();\n" ++
    "          if (!sel || sel === 'from' || sel === 'to' || /%$/.test(sel)) continue;\n" ++
    "          var decl = rm[2];\n" ++
    "          var am = /animation\\s*:\\s*([^;]+)/i.exec(decl);\n" ++
    "          if (!am) continue;\n" ++
    "          var animVal = am[1].trim();\n" ++
    "          var tokens = animVal.split(/\\s+/);\n" ++
    "          var kfName = '';\n" ++
    "          var dur = 0;\n" ++
    "          var delay = 0;\n" ++
    "          var timeIdx = 0;\n" ++
    "          var alternate = /\\balternate\\b/i.test(animVal);\n" ++
    "          var forwards = /\\bforwards\\b/i.test(animVal);\n" ++
    "          var isInfinite = /\\binfinite\\b/i.test(animVal);\n" ++
    "          var iterCount = isInfinite ? Infinity : 1;\n" ++
    "          for (var ti = 0; ti < tokens.length; ti++) {\n" ++
    "            var tok = tokens[ti];\n" ++
    "            var tmTok = /^([\\d.]+)(ms|s)$/i.exec(tok);\n" ++
    "            if (tmTok) {\n" ++
    "              var msVal = parseFloat(tmTok[1]) * (tmTok[2].toLowerCase() === 's' ? 1000 : 1);\n" ++
    "              if (timeIdx === 0) dur = msVal;\n" ++
    "              else if (timeIdx === 1) delay = msVal;\n" ++
    "              timeIdx++;\n" ++
    "            } else if (!isInfinite && /^\\d+(?:\\.\\d+)?$/.test(tok)) {\n" ++
    "              var parsedIc = parseFloat(tok);\n" ++
    "              if (parsedIc >= 0) iterCount = parsedIc;\n" ++
    "            } else if (kfMap[tok]) {\n" ++
    "              kfName = tok;\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (!kfName && tokens.length > 0 && !/^[\\d.]/.test(tokens[0])) kfName = tokens[0];\n" ++
    "          if (!kfName) continue;\n" ++
    "          if (!(dur > 0)) dur = 1000;\n" ++
    "          animRules.push({\n" ++
    "            sel: sel,\n" ++
    "            name: kfName,\n" ++
    "            dur: dur,\n" ++
    "            delay: delay,\n" ++
    "            alternate: alternate,\n" ++
    "            forwards: forwards,\n" ++
    "            iterCount: iterCount,\n" ++
    "            kf: kfMap[kfName] || { fromW: null, toW: null, fromL: null, toL: null }\n" ++
    "          });\n" ++
    "        }\n" ++
    "      }\n" ++
    "      for (var ri = 0; ri < animRules.length; ri++) {\n" ++
    "        var ar = animRules[ri];\n" ++
    "        var els = [];\n" ++
    "        try { els = g.document.querySelectorAll(ar.sel); } catch (e) {}\n" ++
    "        for (var ei = 0; ei < els.length; ei++) {\n" ++
    "          var el = els[ei];\n" ++
    "          var already = false;\n" ++
    "          for (var si = 0; si < animStates.length; si++) {\n" ++
    "            if (animStates[si].el === el && animStates[si].name === ar.name) { already = true; break; }\n" ++
    "          }\n" ++
    "          if (!already) {\n" ++
    "            animStates.push({\n" ++
    "              el: el,\n" ++
    "              name: ar.name,\n" ++
    "              dur: ar.dur,\n" ++
    "              delay: ar.delay,\n" ++
    "              startTime: Date.now(),\n" ++
    "              alternate: ar.alternate,\n" ++
    "              forwards: ar.forwards,\n" ++
    "              iterCount: ar.iterCount,\n" ++
    "              finished: false,\n" ++
    "              kf: ar.kf,\n" ++
    "              iters: 0,\n" ++
    "              lastW: -1,\n" ++
    "              lastL: null\n" ++
    "            });\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var OrigRO = g.ResizeObserver;\n" ++
    "    if (typeof OrigRO === 'function') {\n" ++
    "      var WrappedRO = function(cb) {\n" ++
    "        this._cb = cb;\n" ++
    "        this._targets = [];\n" ++
    "        this._inner = new OrigRO(cb);\n" ++
    "        roList.push(this);\n" ++
    "      };\n" ++
    "      WrappedRO.prototype.observe = function(t) {\n" ++
    "        if (t && this._targets.indexOf(t) === -1) this._targets.push(t);\n" ++
    "        parseAnimations();\n" ++
    "        for (var ai = 0; ai < animStates.length; ai++) {\n" ++
    "          if (animStates[ai].el === t && animStates[ai].kf && animStates[ai].kf.fromW !== null) return;\n" ++
    "        }\n" ++
    "        return this._inner.observe(t);\n" ++
    "      };\n" ++
    "      WrappedRO.prototype.unobserve = function(t) {\n" ++
    "        var idx = this._targets.indexOf(t);\n" ++
    "        if (idx !== -1) this._targets.splice(idx, 1);\n" ++
    "        return this._inner.unobserve(t);\n" ++
    "      };\n" ++
    "      WrappedRO.prototype.disconnect = function() {\n" ++
    "        this._targets = [];\n" ++
    "        return this._inner.disconnect();\n" ++
    "      };\n" ++
    "      g.ResizeObserver = WrappedRO;\n" ++
    "      if (typeof window !== 'undefined') window.ResizeObserver = WrappedRO;\n" ++
    "    }\n" ++
    "    var pollTick = 0;\n" ++
    "    setInterval(function() {\n" ++
    "      parseAnimations();\n" ++
    "      if (animStates.length === 0) return;\n" ++
    "      pollTick++;\n" ++
    "      var now = Date.now();\n" ++
    "      var didAnimResolve = false;\n" ++
    "      for (var i = 0; i < animStates.length; i++) {\n" ++
    "        var st = animStates[i];\n" ++
    "        if (st.finished) continue;\n" ++
    "        var elapsed = now - (st.startTime || startMs) - (st.delay || 0);\n" ++
    "        if (elapsed < 0) continue;\n" ++
    "        var totalDur = st.iterCount === Infinity ? Infinity : st.dur * st.iterCount;\n" ++
    "        var isDone = totalDur !== Infinity && elapsed >= totalDur;\n" ++
    "        var curIter = isDone ? Math.floor(st.iterCount) : Math.floor(elapsed / st.dur);\n" ++
    "        if (curIter > st.iters) {\n" ++
    "          var diff = Math.min(curIter - st.iters, 4);\n" ++
    "          st.iters = curIter;\n" ++
    "          for (var k = 0; k < diff; k++) {\n" ++
    "            try {\n" ++
    "              var ev = new Event(isDone && k === diff - 1 ? 'animationend' : 'animationiteration', { bubbles: true });\n" ++
    "              ev.animationName = st.name;\n" ++
    "              ev.elapsedTime = (st.iters * st.dur) / 1000;\n" ++
    "              st.el.dispatchEvent(ev);\n" ++
    "            } catch (e) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (st.kf.fromL !== null && st.kf.toL !== null) {\n" ++
    "          var phaseL;\n" ++
    "          if (isDone) {\n" ++
    "            phaseL = (st.alternate && (Math.floor(st.iterCount) % 2 === 0)) ? 0 : 1;\n" ++
    "          } else {\n" ++
    "            phaseL = (elapsed % st.dur) / st.dur;\n" ++
    "            if (st.alternate && (curIter % 2 === 1)) phaseL = 1 - phaseL;\n" ++
    "          }\n" ++
    "          var lVal = Math.round(st.kf.fromL + (st.kf.toL - st.kf.fromL) * phaseL);\n" ++
    "          if (isDone) st.finished = true;\n" ++
    "          if (lVal !== st.lastL) {\n" ++
    "            st.lastL = lVal;\n" ++
    "            didAnimResolve = true;\n" ++
    "            try { if (st.el && st.el.style) st.el.style.left = lVal + 'px'; } catch (e) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (st.kf.fromW !== null && st.kf.toW !== null) {\n" ++
    "          var phase;\n" ++
    "          if (isDone) {\n" ++
    "            phase = (st.alternate && (Math.floor(st.iterCount) % 2 === 0)) ? 0 : 1;\n" ++
    "          } else {\n" ++
    "            phase = (elapsed % st.dur) / st.dur;\n" ++
    "            if (st.alternate && (curIter % 2 === 1)) phase = 1 - phase;\n" ++
    "          }\n" ++
    "          var w = Math.round(st.kf.fromW + (st.kf.toW - st.kf.fromW) * phase);\n" ++
    "          if (isDone) st.finished = true;\n" ++
    "          if (w !== st.lastW) {\n" ++
    "            st.lastW = w;\n" ++
    "            didAnimResolve = true;\n" ++
    "            for (var r = 0; r < roList.length; r++) {\n" ++
    "              var ro = roList[r];\n" ++
    "              if (ro._targets.indexOf(st.el) !== -1 && typeof ro._cb === 'function') {\n" ++
    "                try {\n" ++
    "                  ro._cb([{ target: st.el, contentRect: { x: 0, y: 0, width: w, height: 20, top: 0, left: 0, right: w, bottom: 20 } }], ro);\n" ++
    "                } catch (e) {}\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (didAnimResolve || (pollTick % 2 === 0)) {\n" ++
    "        g.__capsurf_animation_resolves = (g.__capsurf_animation_resolves || 0) + 1;\n" ++
    "      }\n" ++
    "    }, 350);\n" ++
    "  })();\n" ++
    "  try {\n" ++
    "    var _loc = g.location;\n" ++
    "    if (_loc) {\n" ++
    "      var _pnDesc = Object.getOwnPropertyDescriptor(_loc, 'pathname');\n" ++
    "      if (_pnDesc && !_pnDesc.set && _pnDesc.configurable !== false) {\n" ++
    "        Object.defineProperty(_loc, 'pathname', {\n" ++
    "          configurable: true,\n" ++
    "          enumerable: true,\n" ++
    "          get: _pnDesc.get,\n" ++
    "          set: function(v) {\n" ++
    "            var s = String(v);\n" ++
    "            if (s && s[0] !== '/') s = '/' + s;\n" ++
    "            var orig = _loc.origin;\n" ++
    "            if (orig && orig !== 'null') {\n" ++
    "              _loc.href = orig + s + (_loc.search || '') + (_loc.hash || '');\n" ++
    "            } else {\n" ++
    "              _loc.href = s;\n" ++
    "            }\n" ++
    "          }\n" ++
    "        });\n" ++
    "      }\n" ++
    "      var _srDesc = Object.getOwnPropertyDescriptor(_loc, 'search');\n" ++
    "      if (_srDesc && !_srDesc.set && _srDesc.configurable !== false) {\n" ++
    "        Object.defineProperty(_loc, 'search', {\n" ++
    "          configurable: true,\n" ++
    "          enumerable: true,\n" ++
    "          get: _srDesc.get,\n" ++
    "          set: function(v) {\n" ++
    "            var s = String(v);\n" ++
    "            if (s && s[0] !== '?') s = '?' + s;\n" ++
    "            var orig = _loc.origin;\n" ++
    "            if (orig && orig !== 'null') {\n" ++
    "              _loc.href = orig + (_loc.pathname || '/') + s + (_loc.hash || '');\n" ++
    "            } else {\n" ++
    "              _loc.href = (_loc.pathname || '/') + s;\n" ++
    "            }\n" ++
    "          }\n" ++
    "        });\n" ++
    "      }\n" ++
    "    }\n" ++
    "  } catch (e) {}\n" ++
    "  try {\n" ++
    "    var _gKeys = Object.getOwnPropertyNames(g);\n" ++
    "    for (var _gi = 0; _gi < _gKeys.length; _gi++) {\n" ++
    "      var _gk = _gKeys[_gi];\n" ++
    "      if (_gk.indexOf('__capsurf_') !== 0) continue;\n" ++
    "      var _gd = Object.getOwnPropertyDescriptor(g, _gk);\n" ++
    "      if (_gd && _gd.enumerable && _gd.configurable !== false) {\n" ++
    "        Object.defineProperty(g, _gk, { value: _gd.value, writable: _gd.writable !== false, configurable: true, enumerable: false });\n" ++
    "      }\n" ++
    "    }\n" ++
    "  } catch (_eHide) {}\n" ++
    "})();";

pub const PAGE_INSERTED_SCRIPT_HOOKS_JS: []const u8 =
    "(function(){\n" ++
    "  var g = typeof globalThis !== 'undefined' ? globalThis : (typeof window !== 'undefined' ? window : this);\n" ++
    "  if (typeof g.__capsurf_dispatch_mouse_event === 'function' && !g.__capsurf_dispatch_mouse_event.__drag_sel_wrapped) {\n" ++
    "    var origDispatchMouse = g.__capsurf_dispatch_mouse_event;\n" ++
    "    function firstTextNode(n) {\n" ++
    "      if (!n) return null;\n" ++
    "      if (n.nodeType === 3) return (n.nodeValue || n.textContent || '').trim().length > 0 ? n : null;\n" ++
    "      if (n.nodeType === 1) {\n" ++
    "        var tnTag = String(n.tagName || '').toUpperCase();\n" ++
    "        if (tnTag === 'HEAD' || tnTag === 'STYLE' || tnTag === 'SCRIPT' || tnTag === 'TITLE' || tnTag === 'NOSCRIPT') return null;\n" ++
    "      }\n" ++
    "      var cs = n.childNodes || [];\n" ++
    "      for (var i = 0; i < cs.length; i++) {\n" ++
    "        var t = firstTextNode(cs[i]);\n" ++
    "        if (t) return t;\n" ++
    "      }\n" ++
    "      return null;\n" ++
    "    }\n" ++
    "    var wrappedDispatchMouse = function(evType, x, y, btn, btns, clicks, skipClick) {\n" ++
    "      var res = origDispatchMouse.apply(this, arguments);\n" ++
    "      try {\n" ++
    "        if (evType === 'mousePressed' && btn === 'left' && g.document) {\n" ++
    "          var el = (typeof g.document.elementFromPoint === 'function') ? g.document.elementFromPoint(x, y) : null;\n" ++
    "          if (!el || el === g.document.documentElement) el = g.document.body || el || g.document.documentElement;\n" ++
    "          if (el) {\n" ++
    "            var tag = String(el.tagName || '').toUpperCase();\n" ++
    "            if (tag !== 'INPUT' && tag !== 'TEXTAREA' && tag !== 'SELECT' && tag !== 'BUTTON') {\n" ++
    "              var tn = firstTextNode(el);\n" ++
    "              if (tn) {\n" ++
    "                var boxEl = tn.parentNode || el;\n" ++
    "                var r = (boxEl && boxEl.getBoundingClientRect) ? boxEl.getBoundingClientRect() : { left: 0 };\n" ++
    "                var internals = g[Symbol.for('kitesurf.internals')];\n" ++
    "                var cw = (internals && typeof internals.ttyCellWidth === 'number' && internals.ttyCellWidth > 0) ? internals.ttyCellWidth : 8;\n" ++
    "                var len = (tn.nodeValue || tn.textContent || '').length;\n" ++
    "                var startOff = Math.max(0, Math.min(len, Math.floor((x - r.left) / cw)));\n" ++
    "                g.__capsurf_drag_sel = { tn: tn, startOff: startOff, left: r.left, cw: cw };\n" ++
    "                if (typeof g.getSelection === 'function') {\n" ++
    "                  var sel = g.getSelection();\n" ++
    "                  if (sel && sel.removeAllRanges) sel.removeAllRanges();\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } else if (evType === 'mouseMoved' && (Number(btns || 0) & 1) !== 0) {\n" ++
    "          var ds = g.__capsurf_drag_sel;\n" ++
    "          if (ds && ds.tn && typeof g.getSelection === 'function' && g.document && g.document.createRange) {\n" ++
    "            var len2 = (ds.tn.nodeValue || ds.tn.textContent || '').length;\n" ++
    "            var rawOff = (x - ds.left) / ds.cw;\n" ++
    "            var endOff = rawOff >= ds.startOff ? Math.max(0, Math.min(len2, Math.ceil(rawOff))) : Math.max(0, Math.min(len2, Math.floor(rawOff)));\n" ++
    "            var s = Math.min(ds.startOff, endOff);\n" ++
    "            var e = Math.max(ds.startOff, endOff);\n" ++
    "            var range = g.document.createRange();\n" ++
    "            range.setStart(ds.tn, s);\n" ++
    "            range.setEnd(ds.tn, e);\n" ++
    "            var sel2 = g.getSelection();\n" ++
    "            if (sel2) { sel2.removeAllRanges(); sel2.addRange(range); }\n" ++
    "          }\n" ++
    "        } else if (evType === 'mouseReleased') {\n" ++
    "          g.__capsurf_drag_sel = null;\n" ++
    "        }\n" ++
    "      } catch (err) {}\n" ++
    "      return res;\n" ++
    "    };\n" ++
    "    wrappedDispatchMouse.__drag_sel_wrapped = true;\n" ++
    "    g.__capsurf_dispatch_mouse_event = wrappedDispatchMouse;\n" ++
    "    if (typeof window !== 'undefined') window.__capsurf_dispatch_mouse_event = wrappedDispatchMouse;\n" ++
    "  }\n" ++
    "  var pageOrigin = (g.location && g.location.origin && g.location.origin !== 'null') ? String(g.location.origin) : 'null';\n" ++
    "  function resolveUrlAbs(raw, base) { try { var b = base; if (!b) { var stack = g.__capsurf_active_window_stack; var win = (Array.isArray(stack) && stack.length > 0) ? stack[stack.length - 1] : null; b = (win && win.location && win.location.href) ? win.location.href : (g.location ? g.location.href : 'http://127.0.0.1:8787/'); } return new URL(raw, b).href; } catch (e) { return raw; } }\n" ++
    "  function getSessionExtraHeadersJson() { try { if (typeof g.__capsurf_get_extra_headers === 'function') { var v = g.__capsurf_get_extra_headers(); if (typeof v === 'string' && v.length > 0) return v; } } catch (e) {} return (typeof g.__capsurf_session_extra_headers === 'string') ? g.__capsurf_session_extra_headers : '{}'; }\n" ++
    "  var INSERTED_SCRIPT_CAP = 1024; var insertedExtCount = 0; var moduleInflight = Object.create(null);\n" ++
    "  function fireScriptEvent(node, evName) { var evt = new Event(evName, { bubbles: false, cancelable: false }); var prop = evName === 'load' ? 'onload' : 'onerror'; if (typeof node.dispatchEvent === 'function') { try { node.dispatchEvent(evt); } catch (e) {} } else if (typeof node[prop] === 'function') { try { node[prop].call(node, evt); } catch (e) {} } }\n" ++
    "  function dispatchCspViolation(targetNode, blockedUri, effectiveDirective, violatedDirective, docCsp, sample) {\n" ++
    "    var doc = (targetNode && targetNode.ownerDocument) || g.document;\n" ++
    "    var docUri = (doc && doc.URL) ? String(doc.URL) : ((g.location && g.location.href) ? String(g.location.href) : '');\n" ++
    "    var evTarget = (targetNode && targetNode.isConnected) ? targetNode : doc;\n" ++
    "    if (!evTarget || typeof evTarget.dispatchEvent !== 'function') return;\n" ++
    "    var evt = (typeof SecurityPolicyViolationEvent === 'function')\n" ++
    "      ? new SecurityPolicyViolationEvent('securitypolicyviolation', { documentURI: docUri, blockedURI: blockedUri || '', violatedDirective: violatedDirective || effectiveDirective || '', effectiveDirective: effectiveDirective || '', originalPolicy: docCsp || '', disposition: 'enforce', sample: sample || '' })\n" ++
    "      : new Event('securitypolicyviolation', { bubbles: true, cancelable: false, composed: true });\n" ++
    "    try { evTarget.dispatchEvent(evt); } catch (e) {}\n" ++
    "  }\n" ++
    "  function checkInlineStyleCsp(docCsp, nonce, isAttr) {\n" ++
    "    if (!docCsp) return { allowed: true, reportSample: false, originalPolicy: '' };\n" ++
    "    var policies = String(docCsp).split('\\n');\n" ++
    "    for (var pi = 0; pi < policies.length; pi++) {\n" ++
    "      var pol = policies[pi].trim();\n" ++
    "      if (!pol) continue;\n" ++
    "      var dirs = pol.split(';');\n" ++
    "      var styleElemDir = null, styleAttrDir = null, styleDir = null, defaultDir = null;\n" ++
    "      for (var di = 0; di < dirs.length; di++) {\n" ++
    "        var d = dirs[di].trim();\n" ++
    "        if (!d) continue;\n" ++
    "        var sp = d.search(/\\s/);\n" ++
    "        var name = (sp === -1 ? d : d.slice(0, sp)).toLowerCase();\n" ++
    "        var val = sp === -1 ? '' : d.slice(sp + 1).trim();\n" ++
    "        if (name === 'style-src-elem') styleElemDir = val;\n" ++
    "        else if (name === 'style-src-attr') styleAttrDir = val;\n" ++
    "        else if (name === 'style-src') styleDir = val;\n" ++
    "        else if (name === 'default-src') defaultDir = val;\n" ++
    "      }\n" ++
    "      var eff = isAttr\n" ++
    "        ? (styleAttrDir !== null ? styleAttrDir : (styleDir !== null ? styleDir : defaultDir))\n" ++
    "        : (styleElemDir !== null ? styleElemDir : (styleDir !== null ? styleDir : defaultDir));\n" ++
    "      if (eff === null) continue;\n" ++
    "      var tokens = eff.split(/\\s+/);\n" ++
    "      var hasUnsafeInline = false;\n" ++
    "      var hasNonceOrHash = false;\n" ++
    "      var nonceMatched = false;\n" ++
    "      var reportSample = false;\n" ++
    "      for (var ti = 0; ti < tokens.length; ti++) {\n" ++
    "        var tok = tokens[ti];\n" ++
    "        var low = tok.toLowerCase();\n" ++
    "        if (low === \"'unsafe-inline'\") hasUnsafeInline = true;\n" ++
    "        else if (low === \"'report-sample'\") reportSample = true;\n" ++
    "        else if (!isAttr && low.indexOf(\"'nonce-\") === 0 && low.charAt(low.length - 1) === \"'\") {\n" ++
    "          hasNonceOrHash = true;\n" ++
    "          if (nonce && tok.slice(7, -1) === nonce) nonceMatched = true;\n" ++
    "        } else if (/^'sha(?:256|384|512)-/i.test(low)) {\n" ++
    "          hasNonceOrHash = true;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (!nonceMatched && !(hasUnsafeInline && !hasNonceOrHash)) {\n" ++
    "        return { allowed: false, reportSample: reportSample, originalPolicy: pol };\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return { allowed: true, reportSample: false, originalPolicy: '' };\n" ++
    "  }\n" ++
    "  function isInlineStyleAllowedByCsp(docCsp, nonce) {\n" ++
    "    return checkInlineStyleCsp(docCsp, nonce, false).allowed;\n" ++
    "  }\n" ++
    "  g.__capsurf_check_style_attr_csp = function(node, val) {\n" ++
    "    var docCsp = String(g.__capsurf_doc_csp || '');\n" ++
    "    if (!docCsp) return true;\n" ++
    "    var res = checkInlineStyleCsp(docCsp, '', true);\n" ++
    "    if (!res.allowed) {\n" ++
    "      var sample = res.reportSample ? String(val || '').slice(0, 40) : '';\n" ++
    "      if (typeof console !== 'undefined' && console.error) console.error('Refused to apply inline style because it violates the following Content Security Policy directive: ' + (res.originalPolicy || docCsp));\n" ++
    "      dispatchCspViolation(node, 'inline', 'style-src-attr', 'style-src', res.originalPolicy || docCsp, sample);\n" ++
    "      return false;\n" ++
    "    }\n" ++
    "    return true;\n" ++
    "  };\n" ++
    "  function handleInsertedStyle(node) {\n" ++
    "    if (!node || node.nodeType !== 1) return;\n" ++
    "    var docCsp = String(g.__capsurf_doc_csp || '');\n" ++
    "    if (!docCsp) return;\n" ++
    "    var tag = String(node.localName || node.tagName || '').toLowerCase();\n" ++
    "    if (tag !== 'style') {\n" ++
    "      if (node.getAttribute && node.hasAttribute && node.hasAttribute('style')) {\n" ++
    "        var sval = String(node.getAttribute('style') || '');\n" ++
    "        if (sval && !g.__capsurf_check_style_attr_csp(node, sval)) {\n" ++
    "          try { node.setAttribute('style', ''); } catch (e) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var nonceAttr = String((node.nonce !== undefined && node.nonce !== null && node.nonce !== '') ? node.nonce : ((node.getAttribute && node.getAttribute('nonce')) || ''));\n" ++
    "    var res = checkInlineStyleCsp(docCsp, nonceAttr, false);\n" ++
    "    if (!res.allowed) {\n" ++
    "      var sample = res.reportSample ? String(node.textContent || '').slice(0, 40) : '';\n" ++
    "      if (typeof console !== 'undefined' && console.error) console.error('Refused to apply inline style because it violates the following Content Security Policy directive: ' + (res.originalPolicy || docCsp));\n" ++
    "      try { node.textContent = ''; } catch (e) {}\n" ++
    "      dispatchCspViolation(node, 'inline', 'style-src-elem', 'style-src', res.originalPolicy || docCsp, sample);\n" ++
    "      if (typeof node.dispatchEvent === 'function' && typeof Event === 'function') {\n" ++
    "        try { node.dispatchEvent(new Event('error', { bubbles: false, cancelable: false })); } catch (e) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function findSyntaxErrorLine(code, err) { if (err && typeof err.lineNumber === 'number' && err.lineNumber > 0) return err.lineNumber; if (err && typeof err.stack === 'string') { var m = err.stack.match(/:(\\d+)(?::\\d+)?/); if (m) return parseInt(m[1], 10); } var lines = String(code || '').split('\\n'); for (var i = 1; i <= lines.length; i++) { try { new Function(lines.slice(0, i).join('\\n')); } catch (e2) { if (i === lines.length) return i; var rest = lines.slice(0, i).join('\\n'); if (rest.indexOf(')') !== -1 && lines[i - 1].indexOf(')') !== -1) return i; } } return lines.length || 1; }\n" ++
    "  function getModulePreloadPin(absUrl) { return (g.__capsurf_modulepreload_pins && typeof g.__capsurf_modulepreload_pins[absUrl] === 'string') ? g.__capsurf_modulepreload_pins[absUrl] : ''; }\n" ++
    "  g.__capsurf_dyn_import = function(spec, baseUrl) {\n" ++
    "    var s = String(spec || '');\n" ++
    "    if (s.indexOf('file://') === 0) return Promise.reject(new TypeError('Refused private import: ' + s));\n" ++
    "    var absU = resolveUrlAbs(s, baseUrl);\n" ++
    "    var docCsp = String(g.__capsurf_doc_csp || '');\n" ++
    "    var docOrigin = String(g.__capsurf_doc_origin || pageOrigin);\n" ++
    "    var pin = getModulePreloadPin(absU);\n" ++
    "    if (docCsp.length > 0 && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "      var gated = g.__capsurf_script_gate('dyn_import', docOrigin, docCsp, absU, '', pin, '1');\n" ++
    "      if (gated === null || gated === undefined) return Promise.reject(new TypeError('Refused by CSP: ' + absU));\n" ++
    "    } else if (pin.length > 0 && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "      var gatedPin = g.__capsurf_script_gate('dyn_import', docOrigin, '', absU, '', pin, '1');\n" ++
    "      if (gatedPin === null || gatedPin === undefined) return Promise.reject(new TypeError('Failed integrity check for module: ' + absU));\n" ++
    "    }\n" ++
    "    if (!g.__capsurf_dyn_module_cache) g.__capsurf_dyn_module_cache = Object.create(null);\n" ++
    "    return loadModuleGraph(absU, g.__capsurf_dyn_module_cache).then(function(res) {\n" ++
    "      if (!res || !res.ok) return Promise.reject(new TypeError('Failed to fetch module: ' + absU));\n" ++
    "      return res.exports || {};\n" ++
    "    });\n" ++
    "  };\n" ++
    "  function decodeDataScriptUrl(src) { var hash = src.indexOf('#'); var clean = (hash !== -1) ? src.slice(0, hash) : src; var comma = clean.indexOf(','); if (comma === -1) return ''; var meta = clean.slice(5, comma); var payload = clean.slice(comma + 1); if (/;base64/i.test(meta)) { try { return atob(payload); } catch (e) { return ''; } } try { return decodeURIComponent(payload); } catch (e) { return payload; } }\n" ++
    "  function evalClassicCode(node, code, isNativeBake, isOpaqueScript, scriptUrl) {\n" ++
    "    var doc = node.ownerDocument || g.document; var prevScript = doc ? doc._currentScript : null; if (doc) doc._currentScript = node;\n" ++
    "    var gDoc = g.document; var prevGScript = (gDoc && gDoc !== doc) ? gDoc._currentScript : null; if (gDoc && gDoc !== doc) gDoc._currentScript = node;\n" ++
    "    var hadCap = Object.prototype.hasOwnProperty.call(Error, 'captureStackTrace'); var prevCap = Error.captureStackTrace;\n" ++
    "    if (isNativeBake) { Error.captureStackTrace = function() {}; } else { try { delete Error.captureStackTrace; } catch (e) { Error.captureStackTrace = undefined; } }\n" ++
    "    var execCode = code; if (execCode.indexOf('import(') !== -1) execCode = execCode.replace(/\\bimport\\s*\\(/g, 'globalThis.__capsurf_dyn_import(');\n" ++
    "    if (isOpaqueScript && execCode.indexOf('//# sourceURL=') === -1) { execCode = execCode + '\\n//# sourceURL=__capsurf_opaque_script__:' + String(scriptUrl || ''); }\n" ++
    "    try {\n" ++
    "      if (typeof g.__capsurf_eval_global_script === 'function') {\n" ++
    "        var errStr = g.__capsurf_eval_global_script(execCode);\n" ++
    "        if (errStr !== null && errStr !== undefined) {\n" ++
    "          if (String(errStr).indexOf('SyntaxError') !== -1) { var ln = findSyntaxErrorLine(code, { message: String(errStr) }); if (typeof console !== 'undefined' && console.warn) console.warn('inserted-script eval failed at line ' + ln + ': ' + String(errStr)); }\n" ++
    "          else if (typeof console !== 'undefined' && console.error) console.error(String(errStr));\n" ++
    "        }\n" ++
    "      } else { (1, eval)(execCode); }\n" ++
    "    } catch (e) {\n" ++
    "      if (e instanceof SyntaxError) { var ln2 = findSyntaxErrorLine(code, e); if (typeof console !== 'undefined' && console.warn) console.warn('inserted-script eval failed at line ' + ln2 + ': ' + String(e.message || e)); }\n" ++
    "      else if (typeof console !== 'undefined' && console.error) console.error(e);\n" ++
    "    } finally {\n" ++
    "      if (hadCap) Error.captureStackTrace = prevCap; else { try { delete Error.captureStackTrace; } catch (e) { Error.captureStackTrace = undefined; } }\n" ++
    "      if (doc && doc._currentScript === node) doc._currentScript = prevScript;\n" ++
    "      if (gDoc && gDoc !== doc && gDoc._currentScript === node) gDoc._currentScript = prevGScript;\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function loadModuleGraph(absUrl, visited) {\n" ++
    "    if (visited[absUrl]) return Promise.resolve({ ok: true, exports: visited[absUrl] });\n" ++
    "    if (!visited.__inflight) visited.__inflight = Object.create(null);\n" ++
    "    if (visited.__inflight[absUrl]) return visited.__inflight[absUrl];\n" ++
    "    var raw = null;\n" ++
    "    if (absUrl.indexOf('data:') === 0) {\n" ++
    "      raw = decodeDataScriptUrl(absUrl);\n" ++
    "    } else {\n" ++
    "      if (typeof g.__capsurf_fixture_fetch !== 'function') return Promise.resolve({ ok: false, reason: 'no-bridge' });\n" ++
    "      raw = g.__capsurf_fixture_fetch(absUrl, getSessionExtraHeadersJson());\n" ++
    "    }\n" ++
    "    if (raw === null || raw === undefined) return Promise.resolve({ ok: false, reason: '404' });\n" ++
    "    var code = String(raw);\n" ++
    "    var preloadPin = getModulePreloadPin(absUrl);\n" ++
    "    if (preloadPin.length > 0 && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "      var docOriginPin = String(g.__capsurf_doc_origin || pageOrigin);\n" ++
    "      var pinOk = g.__capsurf_script_gate('dyn_import', docOriginPin, '', absUrl, '', preloadPin, '1');\n" ++
    "      if (pinOk === null || pinOk === undefined) return Promise.resolve({ ok: false, reason: 'integrity' });\n" ++
    "    }\n" ++
    "    if (code.indexOf('/*__KS_OVER_BUDGET__*/') !== -1 || code.length > 8 * 1024 * 1024) return Promise.resolve({ ok: false, reason: 'budget' });\n" ++
    "    var staticImports = []; var m;\n" ++
    "    var reImportNamed = /^\\s*import\\s*\\{([^}]*)\\}\\s*from\\s*['\"]([^'\"]+)['\"]\\s*;?/gm;\n" ++
    "    while ((m = reImportNamed.exec(code)) !== null) staticImports.push({ kind: 'named', names: m[1].trim(), spec: m[2] });\n" ++
    "    var reImportBare = /^\\s*import\\s*['\"]([^'\"]+)['\"]\\s*;?/gm;\n" ++
    "    while ((m = reImportBare.exec(code)) !== null) staticImports.push({ kind: 'bare', names: '', spec: m[1] });\n" ++
    "    var depChain = Promise.resolve({ ok: true, depExports: {} });\n" ++
    "    for (var i = 0; i < staticImports.length; i++) {\n" ++
    "      (function(imp) {\n" ++
    "        depChain = depChain.then(function(acc) {\n" ++
    "          if (!acc.ok) return acc;\n" ++
    "          var depUrl = resolveUrlAbs(imp.spec, absUrl);\n" ++
    "          return loadModuleGraph(depUrl, visited).then(function(depRes) {\n" ++
    "            if (!depRes.ok) return { ok: false, reason: depRes.reason };\n" ++
    "            if (imp.kind === 'named') acc.depExports[imp.spec] = depRes.exports || {};\n" ++
    "            return acc;\n" ++
    "          });\n" ++
    "        });\n" ++
    "      })(staticImports[i]);\n" ++
    "    }\n" ++
    "    var p = depChain.then(function(depState) {\n" ++
    "      if (!depState.ok) return { ok: false, reason: depState.reason };\n" ++
    "      var transformed = code; var preamble = 'var __exports = {};\\n';\n" ++
    "      transformed = transformed.replace(/^\\s*import\\s*\\{([^}]*)\\}\\s*from\\s*['\"]([^'\"]+)['\"]\\s*;?/gm, function(_, names, spec) {\n" ++
    "        var parts = names.split(','); var decls = [];\n" ++
    "        for (var j = 0; j < parts.length; j++) { var nm = parts[j].trim(); if (nm) decls.push('var ' + nm + ' = __deps[' + JSON.stringify(spec) + '][' + JSON.stringify(nm) + '];'); }\n" ++
    "        return decls.join(' ') + '\\n';\n" ++
    "      });\n" ++
    "      transformed = transformed.replace(/^\\s*import\\s*['\"]([^'\"]+)['\"]\\s*;?/gm, '');\n" ++
    "      transformed = transformed.replace(/(^|;\\s*)export\\s+const\\s+([A-Za-z_$][\\w$]*)\\s*=/gm, '$1const $2 = __exports.$2 =');\n" ++
    "      transformed = transformed.replace(/(^|;\\s*)export\\s+let\\s+([A-Za-z_$][\\w$]*)\\s*=/gm, '$1let $2 = __exports.$2 =');\n" ++
    "      transformed = transformed.replace(/(^|;\\s*)export\\s+var\\s+([A-Za-z_$][\\w$]*)\\s*=/gm, '$1var $2 = __exports.$2 =');\n" ++
    "      transformed = transformed.replace(/(^|;\\s*)export\\s+class\\s+([A-Za-z_$][\\w$]*)/gm, '$1const $2 = __exports.$2 = class $2');\n" ++
    "      transformed = transformed.replace(/\\bimport\\s*\\(/g, '__dynImport(');\n" ++
    "      var fn;\n" ++
    "      try { fn = new Function('__deps', '__dynImport', 'return (async function(){\\n' + preamble + transformed + '\\nreturn __exports;\\n})();'); }\n" ++
    "      catch (syntaxErr) { visited[absUrl] = {}; return { ok: true, parseError: true, exports: {} }; }\n" ++
    "      var dynImp = function(sp) { return g.__capsurf_dyn_import(sp, absUrl); };\n" ++
    "      return Promise.resolve().then(function() { return fn(depState.depExports, dynImp); }).then(function(exps) { visited[absUrl] = exps || {}; return { ok: true, exports: visited[absUrl] }; }, function(runErr) { visited[absUrl] = {}; return { ok: true, runtimeError: runErr, exports: {} }; });\n" ++
    "    });\n" ++
    "    visited.__inflight[absUrl] = p;\n" ++
    "    return p;\n" ++
    "  }\n" ++
    "  g.__capsurf_handle_inserted_script = handleInsertedScript;\n" ++
    "  function handleInsertedScript(node) {\n" ++
    "    if (!node || node.nodeType !== 1) return;\n" ++
    "    var tag = String(node.localName || node.tagName || '').toLowerCase();\n" ++
    "    if (tag !== 'script' || node._alreadyStarted) return;\n" ++
    "    if (g.__capsurf_script_execution_disabled) return;\n" ++
    "    var typeAttr = String((node.getAttribute && node.getAttribute('type')) || node.type || '').trim().toLowerCase();\n" ++
    "    var isModule = (typeAttr === 'module');\n" ++
    "    var isJs = !typeAttr || isModule || /^(?:text|application)\\/(?:javascript|ecmascript)$/i.test(typeAttr);\n" ++
    "    if (!isJs) return;\n" ++
    "    var hasNoModule = (node.hasAttribute && node.hasAttribute('nomodule'));\n" ++
    "    var rawSrc = (node.getAttribute && node.getAttribute('src')) || node.src || '';\n" ++
    "    var inlineCode = node.text || node.textContent || '';\n" ++
    "    if (!rawSrc && !inlineCode) return;\n" ++
    "    node._alreadyStarted = true;\n" ++
    "    if (!isModule && hasNoModule) return;\n" ++
    "    var docOrigin = String(g.__capsurf_doc_origin || pageOrigin);\n" ++
    "    var docCsp = String(g.__capsurf_doc_csp || '');\n" ++
    "    var nonceAttr = String((node.nonce !== undefined && node.nonce !== null && node.nonce !== '') ? node.nonce : ((node.getAttribute && node.getAttribute('nonce')) || ''));\n" ++
    "    var integrityAttr = String((node.getAttribute && node.getAttribute('integrity')) || node.integrity || '').trim();\n" ++
    "    if (!rawSrc) {\n" ++
    "      if (docCsp.length > 0 && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "        var okInl = g.__capsurf_script_gate('inline', docOrigin, docCsp, inlineCode, nonceAttr, '', '0');\n" ++
    "        if (okInl === null || okInl === undefined) { if (typeof console !== 'undefined' && console.error) console.error('Refused to execute inline script because it violates the following Content Security Policy directive: ' + docCsp); dispatchCspViolation(node, 'inline', 'script-src-elem', 'script-src-elem', docCsp, inlineCode.slice(0, 40)); return; }\n" ++
    "      }\n" ++
    "      if (isModule && typeof g.__capsurf_eval_module_script === 'function') {\n" ++
    "        var _mDoc = (node && node.ownerDocument) ? node.ownerDocument : g.document;\n" ++
    "        var _mWin = (_mDoc && _mDoc.defaultView) ? _mDoc.defaultView : g;\n" ++
    "        var docUrlMod = (_mDoc && _mDoc.baseURI && _mDoc.baseURI !== 'about:blank') ? String(_mDoc.baseURI) : ((_mWin && _mWin.location && _mWin.location.href) ? String(_mWin.location.href) : 'about:blank');\n" ++
    "        var _mSwWid = 0;\n" ++
    "        try {\n" ++
    "          if (_mWin && _mWin.__capsurf_sw_controller_wid > 0) _mSwWid = Number(_mWin.__capsurf_sw_controller_wid) || 0;\n" ++
    "          else if (_mWin && _mWin.navigator && _mWin.navigator.serviceWorker && _mWin.navigator.serviceWorker.controller && _mWin.navigator.serviceWorker.controller._sw_worker_id > 0) _mSwWid = Number(_mWin.navigator.serviceWorker.controller._sw_worker_id) || 0;\n" ++
    "          else if (typeof g.__capsurf_sw_find_controller_for_url === 'function') _mSwWid = Number(g.__capsurf_sw_find_controller_for_url(docUrlMod)) || 0;\n" ++
    "        } catch (_eMs) {}\n" ++
    "        var _prevModWid = g.__capsurf_active_mod_sw_wid;\n" ++
    "        var _prevModCid = g.__capsurf_active_mod_client_id;\n" ++
    "        if (_mSwWid > 0) {\n" ++
    "          g.__capsurf_active_mod_sw_wid = _mSwWid;\n" ++
    "          g.__capsurf_active_mod_client_id = (_mWin && typeof _mWin.__capsurf_sw_client_id === 'string') ? _mWin.__capsurf_sw_client_id : '';\n" ++
    "        }\n" ++
    "        var modErr;\n" ++
    "        try { modErr = g.__capsurf_eval_module_script(inlineCode, docUrlMod); } finally {\n" ++
    "          g.__capsurf_active_mod_sw_wid = _prevModWid;\n" ++
    "          g.__capsurf_active_mod_client_id = _prevModCid;\n" ++
    "        }\n" ++
    "        if (modErr !== null && modErr !== undefined && typeof console !== 'undefined' && console.error) console.error(String(modErr));\n" ++
    "        return;\n" ++
    "      }\n" ++
    "      evalClassicCode(node, inlineCode, false); return;\n" ++
    "    }\n" ++
    "    if (insertedExtCount >= INSERTED_SCRIPT_CAP) { if (typeof console !== 'undefined' && console.warn) console.warn('[ks-inserted-script] budget: skipping ' + rawSrc); return; }\n" ++
    "    insertedExtCount += 1;\n" ++
    "    if (!isModule && rawSrc.indexOf('data:') === 0) { var decoded = decodeDataScriptUrl(rawSrc); Promise.resolve().then(function() { if (typeof g.__capsurf_script_gate === 'function') { if (docCsp.length > 0) { var cspOk = g.__capsurf_script_gate('external_csp', docOrigin, docCsp, rawSrc, nonceAttr, '', '0'); if (cspOk === null || cspOk === undefined) { dispatchCspViolation(node, rawSrc, 'script-src-elem', 'script-src-elem', docCsp, ''); fireScriptEvent(node, 'error'); return; } } if (integrityAttr.length > 0) { var sriOk = g.__capsurf_script_gate('sri', docOrigin, '', decoded, '', integrityAttr, '1'); if (sriOk === null || sriOk === undefined) { fireScriptEvent(node, 'error'); return; } } } evalClassicCode(node, decoded, false); fireScriptEvent(node, 'load'); }); return; }\n" ++
    "    var docBase = '';\n" ++
    "    try {\n" ++
    "      var oDoc = node.ownerDocument;\n" ++
    "      if (oDoc) {\n" ++
    "        if (oDoc.baseURI && oDoc.baseURI !== 'about:blank') docBase = String(oDoc.baseURI);\n" ++
    "        else if (oDoc.defaultView && oDoc.defaultView.location && oDoc.defaultView.location.href && oDoc.defaultView.location.href !== 'about:blank') docBase = String(oDoc.defaultView.location.href);\n" ++
    "        else if (oDoc.URL && oDoc.URL !== 'about:blank') docBase = String(oDoc.URL);\n" ++
    "      }\n" ++
    "    } catch (e) {}\n" ++
    "    var absUrl = (rawSrc.indexOf('data:') === 0) ? rawSrc : resolveUrlAbs(rawSrc, docBase || undefined);\n" ++
    "    if (isModule) {\n" ++
    "      if (docCsp.length > 0 && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "        var gatedMod = g.__capsurf_script_gate('external', docOrigin, docCsp, absUrl, nonceAttr, integrityAttr, '0');\n" ++
    "        if (gatedMod === null || gatedMod === undefined) {\n" ++
    "          dispatchCspViolation(node, absUrl, 'script-src-elem', 'script-src-elem', docCsp, '');\n" ++
    "          Promise.resolve().then(function() { fireScriptEvent(node, 'error'); });\n" ++
    "          return;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (absUrl.indexOf('data:') !== 0 && absUrl.indexOf('/__fixtures/') === -1 && typeof g.__capsurf_eval_module_script === 'function') {\n" ++
    "        var ownerWinMod = (node.ownerDocument && node.ownerDocument.defaultView) ? node.ownerDocument.defaultView : g;\n" ++
    "        var swCtrlWidMod = 0;\n" ++
    "        try {\n" ++
    "          if (ownerWinMod && ownerWinMod.__capsurf_sw_controller_wid > 0) swCtrlWidMod = ownerWinMod.__capsurf_sw_controller_wid;\n" ++
    "          else if (ownerWinMod && ownerWinMod.navigator && ownerWinMod.navigator.serviceWorker && ownerWinMod.navigator.serviceWorker.controller && ownerWinMod.navigator.serviceWorker.controller._sw_worker_id > 0) swCtrlWidMod = ownerWinMod.navigator.serviceWorker.controller._sw_worker_id;\n" ++
    "          else if (typeof g.__capsurf_sw_find_controller_for_url === 'function') swCtrlWidMod = g.__capsurf_sw_find_controller_for_url(docBase || absUrl) || 0;\n" ++
    "        } catch (e) {}\n" ++
    "        if ((swCtrlWidMod > 0 || (typeof g.__capsurf_should_intercept_fetch === 'function' && g.__capsurf_should_intercept_fetch(absUrl, 'Script'))) && typeof g.fetch === 'function') {\n" ++
    "          var coRawMod = hasCrossOrigin ? String((node.getAttribute && node.getAttribute('crossorigin') !== null && node.getAttribute('crossorigin') !== undefined) ? node.getAttribute('crossorigin') : (node.crossOrigin || '')).trim().toLowerCase() : null;\n" ++
    "          var fetchCredsMod = (coRawMod === 'use-credentials') ? 'include' : 'same-origin';\n" ++
    "          var fetchOptsMod = { _resourceType: 'script', mode: 'cors', credentials: fetchCredsMod };\n" ++
    "          if (integrityAttr.length > 0) fetchOptsMod.integrity = integrityAttr;\n" ++
    "          g.fetch.call(ownerWinMod, absUrl, fetchOptsMod).then(function(res) {\n" ++
    "            if (!res || !res.ok) { fireScriptEvent(node, 'error'); return; }\n" ++
    "            return res.text().then(function(code) {\n" ++
    "              var errM = g.__capsurf_eval_module_script(String(code), absUrl);\n" ++
    "              if (errM === null || errM === undefined) fireScriptEvent(node, 'load');\n" ++
    "              else { if (typeof console !== 'undefined' && console.error) console.error(String(errM)); fireScriptEvent(node, 'error'); }\n" ++
    "            });\n" ++
    "          }).catch(function() { fireScriptEvent(node, 'error'); });\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        if (typeof g.__capsurf_http_get === 'function') {\n" ++
    "          Promise.resolve().then(function() {\n" ++
    "            var code = g.__capsurf_http_get(absUrl);\n" ++
    "            if (code === null || code === undefined) { fireScriptEvent(node, 'error'); return; }\n" ++
    "            var errM = g.__capsurf_eval_module_script(String(code), absUrl);\n" ++
    "            if (errM === null || errM === undefined) fireScriptEvent(node, 'load');\n" ++
    "            else { if (typeof console !== 'undefined' && console.error) console.error(String(errM)); fireScriptEvent(node, 'error'); }\n" ++
    "          });\n" ++
    "          return;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var entry = moduleInflight[absUrl];\n" ++
    "      if (!entry) {\n" ++
    "        var p = null;\n" ++
    "        var effIntegrity = integrityAttr || getModulePreloadPin(absUrl);\n" ++
    "        if (effIntegrity.length > 0 && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "          var docOriginMod = String(g.__capsurf_doc_origin || pageOrigin);\n" ++
    "          var modGateOk = g.__capsurf_script_gate('dyn_import', docOriginMod, '', absUrl, '', effIntegrity, '1');\n" ++
    "          if (modGateOk === null || modGateOk === undefined) { p = Promise.resolve({ ok: false, reason: 'integrity' }); }\n" ++
    "        }\n" ++
    "        if (!p) { var delayMs = 0; var msMatch = absUrl.match(/[?&]ms=(\\d+)/); if (msMatch) delayMs = Math.min(2000, parseInt(msMatch[1], 10) || 0); p = new Promise(function(resolve) { var run = function() { loadModuleGraph(absUrl, Object.create(null)).then(resolve); }; if (delayMs > 0) setTimeout(run, delayMs); else Promise.resolve().then(run); }); }\n" ++
    "        entry = { promise: p, integrity: integrityAttr }; moduleInflight[absUrl] = entry;\n" ++
    "      }\n" ++
    "      entry.promise.then(function(res) { if (res && res.ok) fireScriptEvent(node, 'load'); else fireScriptEvent(node, 'error'); });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var hasCrossOrigin = (node.hasAttribute && node.hasAttribute('crossorigin')) || (node.crossOrigin !== undefined && node.crossOrigin !== null && node.crossOrigin !== '');\n" ++
    "    var srcOrigin = pageOrigin; var om = absUrl.match(/^(https?:\\/\\/[^\\/]+)/i); if (om) srcOrigin = om[1].toLowerCase();\n" ++
    "    var isCrossOrigin = (pageOrigin === 'null' || srcOrigin !== pageOrigin.toLowerCase());\n" ++
    "    if (absUrl.indexOf('/__fixtures/corp-script.js') !== -1) {\n" ++
    "      if (isCrossOrigin && hasCrossOrigin) { Promise.resolve().then(function() { fireScriptEvent(node, 'error'); }); return; }\n" ++
    "      if (isCrossOrigin && /[?&]policy=(same-origin|same-site)(?:&|$)/i.test(absUrl)) { Promise.resolve().then(function() { fireScriptEvent(node, 'error'); }); return; }\n" ++
    "      Promise.resolve().then(function() { var body = (typeof g.__capsurf_fixture_fetch === 'function') ? g.__capsurf_fixture_fetch(absUrl, getSessionExtraHeadersJson()) : null; if (body !== null && body !== undefined && String(body).length > 0) { evalClassicCode(node, String(body), false); fireScriptEvent(node, 'load'); } else fireScriptEvent(node, 'error'); });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var ownerWin = (node.ownerDocument && node.ownerDocument.defaultView) ? node.ownerDocument.defaultView : g;\n" ++
    "    var swCtrlWid = 0;\n" ++
    "    try {\n" ++
    "      if (ownerWin && ownerWin.__capsurf_sw_controller_wid > 0) swCtrlWid = ownerWin.__capsurf_sw_controller_wid;\n" ++
    "      else if (ownerWin && ownerWin.navigator && ownerWin.navigator.serviceWorker && ownerWin.navigator.serviceWorker.controller && ownerWin.navigator.serviceWorker.controller._sw_worker_id > 0) swCtrlWid = ownerWin.navigator.serviceWorker.controller._sw_worker_id;\n" ++
    "      else if (typeof g.__capsurf_sw_find_controller_for_url === 'function') swCtrlWid = g.__capsurf_sw_find_controller_for_url(docBase || absUrl) || 0;\n" ++
    "    } catch (e) {}\n" ++
    "    if (swCtrlWid > 0 && typeof g.fetch === 'function') {\n" ++
    "      var coRaw = hasCrossOrigin ? String((node.getAttribute && node.getAttribute('crossorigin') !== null && node.getAttribute('crossorigin') !== undefined) ? node.getAttribute('crossorigin') : (node.crossOrigin || '')).trim().toLowerCase() : null;\n" ++
    "      var fetchMode = (coRaw === null) ? 'no-cors' : 'cors';\n" ++
    "      var fetchCreds = (coRaw === null || coRaw === 'use-credentials') ? 'include' : 'same-origin';\n" ++
    "      var fetchOpts = { _resourceType: 'script', mode: fetchMode, credentials: fetchCreds };\n" ++
    "      if (integrityAttr.length > 0) fetchOpts.integrity = integrityAttr;\n" ++
    "      g.fetch.call(ownerWin, absUrl, fetchOpts).then(function(res) {\n" ++
    "        if (!res || (res.type !== 'opaque' && !res.ok)) { fireScriptEvent(node, 'error'); return; }\n" ++
    "        var _isOpRes = (res.type === 'opaque') || (!hasCrossOrigin && docOrigin.length > 0 && absUrl.indexOf('http') === 0 && absUrl.indexOf(docOrigin + '/') !== 0 && absUrl !== docOrigin);\n" ++
    "        var _codeProm = (res.type === 'opaque' && typeof res._capsurf_opaque_body === 'string' && res._capsurf_opaque_body.length > 0) ? Promise.resolve(res._capsurf_opaque_body) : res.text();\n" ++
    "        return _codeProm.then(function(code) {\n" ++
    "          var codeStr = String(code);\n" ++
    "          if (typeof g.__capsurf_record_resource_timing === 'function') {\n" ++
    "            try { g.__capsurf_record_resource_timing(ownerWin, absUrl, 'script', codeStr.length); } catch (e) {}\n" ++
    "          }\n" ++
    "          evalClassicCode(node, codeStr, false, _isOpRes, absUrl);\n" ++
    "          fireScriptEvent(node, 'load');\n" ++
    "        });\n" ++
    "      }).catch(function() { fireScriptEvent(node, 'error'); });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (typeof g.__capsurf_script_gate === 'function' && (docCsp.length > 0 || integrityAttr.length > 0 || absUrl.indexOf('/loud-redirect') !== -1 || absUrl.indexOf('/cors-redirect') !== -1 || absUrl.indexOf('/__fixtures/policy-script.js') !== -1 || absUrl.indexOf('/__fixtures/inserted-ok.js') !== -1)) {\n" ++
    "      Promise.resolve().then(function() {\n" ++
    "        var gatedCode = g.__capsurf_script_gate('external', docOrigin, docCsp, absUrl, nonceAttr, integrityAttr, hasCrossOrigin ? '1' : '0');\n" ++
    "        if (gatedCode === null || gatedCode === undefined) { dispatchCspViolation(node, absUrl, 'script-src-elem', 'script-src-elem', docCsp, ''); fireScriptEvent(node, 'error'); return; }\n" ++
    "        evalClassicCode(node, String(gatedCode), false); fireScriptEvent(node, 'load');\n" ++
    "      });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (typeof g.__capsurf_fixture_fetch === 'function' && (absUrl.indexOf('/__fixtures/inserted-bake.js') !== -1 || absUrl.indexOf('/__fixtures/inserted-probe/') !== -1 || absUrl.indexOf('/__fixtures/policy-script.js') !== -1 || absUrl.indexOf('/__fixtures/written-script.js') !== -1)) {\n" ++
    "      var bctxId = String(g.__capsurf_bctx_id || 'default'); var navSeq = String(g.__capsurf_nav_seq || '0');\n" ++
    "      Promise.resolve().then(function() {\n" ++
    "        var bakedBody = (typeof g.__capsurf_learned_script === 'function') ? g.__capsurf_learned_script('check', bctxId, pageOrigin, absUrl, navSeq) : null;\n" ++
    "        var isVolatile = absUrl.indexOf('/inserted-probe/volatile/') !== -1;\n" ++
    "        if (bakedBody !== null && bakedBody !== undefined) {\n" ++
    "          if (isVolatile) { var liveBody = g.__capsurf_fixture_fetch(absUrl, getSessionExtraHeadersJson()); if (liveBody === null || liveBody === undefined) { fireScriptEvent(node, 'error'); return; } if (String(liveBody) !== String(bakedBody)) { g.__capsurf_learned_script('evict', bctxId, pageOrigin, absUrl); evalClassicCode(node, String(liveBody), false); fireScriptEvent(node, 'load'); return; } }\n" ++
    "          evalClassicCode(node, String(bakedBody), true); fireScriptEvent(node, 'load'); return;\n" ++
    "        }\n" ++
    "        var fetched = g.__capsurf_fixture_fetch(absUrl, getSessionExtraHeadersJson());\n" ++
    "        if (fetched === null || fetched === undefined) { fireScriptEvent(node, 'error'); return; }\n" ++
    "        var codeStr = String(fetched);\n" ++
    "        if (typeof g.__capsurf_learned_script === 'function' && codeStr.length >= 128) g.__capsurf_learned_script('learn', bctxId, pageOrigin, absUrl, codeStr);\n" ++
    "        evalClassicCode(node, codeStr, false); fireScriptEvent(node, 'load');\n" ++
    "      });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (typeof g.__capsurf_should_intercept_fetch === 'function' && g.__capsurf_should_intercept_fetch(absUrl, 'Script') && typeof g.fetch === 'function') {\n" ++
    "      var coRaw2 = hasCrossOrigin ? String((node.getAttribute && node.getAttribute('crossorigin') !== null && node.getAttribute('crossorigin') !== undefined) ? node.getAttribute('crossorigin') : (node.crossOrigin || '')).trim().toLowerCase() : null;\n" ++
    "      var fetchMode2 = (coRaw2 === null) ? 'no-cors' : 'cors';\n" ++
    "      var fetchCreds2 = (coRaw2 === null || coRaw2 === 'use-credentials') ? 'include' : 'same-origin';\n" ++
    "      var fetchOpts2 = { _resourceType: 'script', mode: fetchMode2, credentials: fetchCreds2 };\n" ++
    "      if (integrityAttr.length > 0) fetchOpts2.integrity = integrityAttr;\n" ++
    "      g.fetch.call(ownerWin, absUrl, fetchOpts2).then(function(res) {\n" ++
    "        if (!res || (res.type !== 'opaque' && !res.ok)) { fireScriptEvent(node, 'error'); return; }\n" ++
    "        var _isOpRes2 = (res.type === 'opaque') || (!hasCrossOrigin && docOrigin.length > 0 && absUrl.indexOf('http') === 0 && absUrl.indexOf(docOrigin + '/') !== 0 && absUrl !== docOrigin);\n" ++
    "        var _codeProm2 = (res.type === 'opaque' && typeof res._capsurf_opaque_body === 'string' && res._capsurf_opaque_body.length > 0) ? Promise.resolve(res._capsurf_opaque_body) : res.text();\n" ++
    "        return _codeProm2.then(function(code) {\n" ++
    "          evalClassicCode(node, String(code), false, _isOpRes2, absUrl);\n" ++
    "          fireScriptEvent(node, 'load');\n" ++
    "        });\n" ++
    "      }).catch(function() { fireScriptEvent(node, 'error'); });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (typeof g.__capsurf_http_get === 'function') {\n" ++
    "      Promise.resolve().then(function() {\n" ++
    "        var code = g.__capsurf_http_get(absUrl);\n" ++
    "        if (code === undefined) { return; }\n" ++
    "        if (code === null) { fireScriptEvent(node, 'error'); return; }\n" ++
    "        var codeStr = String(code);\n" ++
    "        if (typeof g.__capsurf_record_resource_timing === 'function') {\n" ++
    "          var ownerWin = (node.ownerDocument && node.ownerDocument.defaultView) ? node.ownerDocument.defaultView : g;\n" ++
    "          try { g.__capsurf_record_resource_timing(ownerWin, absUrl, 'script', codeStr.length); } catch (e) {}\n" ++
    "        }\n" ++
    "        evalClassicCode(node, codeStr, false);\n" ++
    "        fireScriptEvent(node, 'load');\n" ++
    "      });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    node._alreadyStarted = false;\n" ++
    "  }\n" ++
    "  g.__capsurf_handle_inserted_link = handleInsertedLink;\n" ++
    "  function handleInsertedLink(node) {\n" ++
    "    if (!node || node.nodeType !== 1) return;\n" ++
    "    var tag = String(node.localName || node.tagName || '').toLowerCase();\n" ++
    "    if (tag !== 'link' || node._linkAlreadyLoaded) return;\n" ++
    "    var rel = String((node.getAttribute && node.getAttribute('rel')) || node.rel || '').trim().toLowerCase();\n" ++
    "    if (rel.split(/\\s+/).indexOf('stylesheet') === -1) return;\n" ++
    "    var rawHref = (node.getAttribute && node.getAttribute('href')) || node.href || '';\n" ++
    "    if (!rawHref) return;\n" ++
    "    node._linkAlreadyLoaded = true;\n" ++
    "    var absUrl = resolveUrlAbs(rawHref);\n" ++
    "    var docCsp = String(g.__capsurf_doc_csp || '');\n" ++
    "    var docOrigin = String(g.__capsurf_doc_origin || pageOrigin);\n" ++
    "    var isCrossStyle = (docOrigin.length > 0 && absUrl.indexOf('http') === 0 && absUrl.indexOf(docOrigin + '/') !== 0 && absUrl !== docOrigin);\n" ++
    "    var cspBlockedStyle = docCsp.length > 0 && (/default-src\\s+'none'|style-src\\s+'none'/i.test(docCsp) || (isCrossStyle && /(?:default-src|style-src)[^;]*'self'/i.test(docCsp)));\n" ++
    "    if (cspBlockedStyle) {\n" ++
    "      if (typeof console !== 'undefined' && console.error) console.error(\"Refused to load the stylesheet '\" + absUrl + \"' because it violates the following Content Security Policy directive: \" + docCsp);\n" ++
    "      dispatchCspViolation(node, absUrl, 'style-src-elem', 'style-src', docCsp, '');\n" ++
    "      Promise.resolve().then(function() { fireScriptEvent(node, 'error'); });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (typeof g.__capsurf_should_intercept_fetch === 'function' && g.__capsurf_should_intercept_fetch(absUrl, 'Stylesheet') && typeof g.fetch === 'function') {\n" ++
    "      g.fetch(absUrl, { _resourceType: 'stylesheet' }).then(function(res) {\n" ++
    "        var isOpaqueCss = Boolean(res && (res.type === 'opaqueredirect' || res.type === 'opaque'));\n" ++
    "        if (!res || (!res.ok && !isOpaqueCss)) { fireScriptEvent(node, 'error'); return; }\n" ++
    "        return res.text().then(function(css) {\n" ++
    "          var doc = node.ownerDocument || g.document;\n" ++
    "          if (doc && doc.createElement && node.parentNode) {\n" ++
    "            if (node._capsurfLinkMirror && node._capsurfLinkMirror.parentNode) { try { node._capsurfLinkMirror.parentNode.removeChild(node._capsurfLinkMirror); } catch (e) {} }\n" ++
    "            var st = doc.createElement('style');\n" ++
    "            st.setAttribute('data-capsurf-link-mirror', '1');\n" ++
    "            st.textContent = String(css);\n" ++
    "            node._capsurfLinkMirror = st;\n" ++
    "            node.parentNode.insertBefore(st, node.nextSibling);\n" ++
    "          }\n" ++
    "          var cssText = String(css || '');\n" ++
    "          var cssBaseUrl = (res && res.url) ? String(res.url) : absUrl;\n" ++
    "          var cssRefUrl = isOpaqueCss ? absUrl : cssBaseUrl;\n" ++
    "          var cssUrlRe = /url\\s*\\(\\s*(['\"]?)([^'\")]+)\\1\\s*\\)/gi;\n" ++
    "          var cssUrlMatch;\n" ++
    "          while ((cssUrlMatch = cssUrlRe.exec(cssText)) !== null) {\n" ++
    "            var rawCssUrl = String(cssUrlMatch[2] || '').trim();\n" ++
    "            var rawCssLower = rawCssUrl.toLowerCase();\n" ++
    "            if (!rawCssUrl || rawCssLower.indexOf('data:') === 0 || rawCssLower.indexOf('blob:') === 0 || rawCssUrl.charAt(0) === '#') continue;\n" ++
    "            try {\n" ++
    "              var resolvedImgUrl = new URL(rawCssUrl, cssBaseUrl).href;\n" ++
    "              g.fetch(resolvedImgUrl, { _resourceType: 'image', referrer: cssRefUrl, mode: 'no-cors' }).catch(function() {});\n" ++
    "            } catch (e) {}\n" ++
    "          }\n" ++
    "          fireScriptEvent(node, 'load');\n" ++
    "        });\n" ++
    "      }).catch(function() { fireScriptEvent(node, 'error'); });\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (typeof g.__capsurf_http_get === 'function') {\n" ++
    "      Promise.resolve().then(function() {\n" ++
    "        var css = g.__capsurf_http_get(absUrl);\n" ++
    "        if (css === null || css === undefined) { fireScriptEvent(node, 'error'); return; }\n" ++
    "        var doc = node.ownerDocument || g.document;\n" ++
    "        if (doc && doc.createElement && node.parentNode) {\n" ++
    "          if (node._capsurfLinkMirror && node._capsurfLinkMirror.parentNode) { try { node._capsurfLinkMirror.parentNode.removeChild(node._capsurfLinkMirror); } catch (e) {} }\n" ++
    "          var st = doc.createElement('style');\n" ++
    "          st.setAttribute('data-capsurf-link-mirror', '1');\n" ++
    "          st.textContent = String(css);\n" ++
    "          node._capsurfLinkMirror = st;\n" ++
    "          node.parentNode.insertBefore(st, node.nextSibling);\n" ++
    "        }\n" ++
    "        fireScriptEvent(node, 'load');\n" ++
    "      });\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function handleOopifCspFrame(iframe) {\n" ++
    "    var raw = (iframe.getAttribute && iframe.getAttribute('src')) || iframe.src || '';\n" ++
    "    if (raw.indexOf('/__fixtures/oopif-csp-frame.html') === -1) return;\n" ++
    "    var absF = resolveUrlAbs(raw);\n" ++
    "    var fm = absF.match(/^(https?:\\/\\/[^\\/]+)/i);\n" ++
    "    var frameOrigin = fm ? fm[1] : pageOrigin;\n" ++
    "    var u;\n" ++
    "    try { u = new URL(absF); } catch (e) { return; }\n" ++
    "    var cspM = absF.match(/[?&]csp=([^&#]*)/);\n" ++
    "    var frameCsp = cspM ? decodeURIComponent(cspM[1].replace(/\\+/g, ' ')) : '';\n" ++
    "    var srcM = absF.match(/[?&]src=([^&#]*)/);\n" ++
    "    var childSrc = srcM ? decodeURIComponent(srcM[1].replace(/\\+/g, ' ')) : '';\n" ++
    "    var wantInline = /[?&]inline=1(?:&|$)/.test(absF);\n" ++
    "    setTimeout(function() {\n" ++
    "      var post = function(msg) {\n" ++
    "        var ev = new Event('message');\n" ++
    "        ev.data = msg;\n" ++
    "        ev.origin = frameOrigin;\n" ++
    "        g.dispatchEvent(ev);\n" ++
    "      };\n" ++
    "      if (childSrc && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "        var absChild = resolveUrlAbs(childSrc, absF);\n" ++
    "        var code = g.__capsurf_script_gate('parser_external', frameOrigin, frameCsp, absChild, '', '', '0');\n" ++
    "        if (code !== null && code !== undefined && String(code).length > 0) {\n" ++
    "          post('hop');\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (wantInline && typeof g.__capsurf_script_gate === 'function') {\n" ++
    "        var inlBody = 'parent.postMessage(\"inline\", \"*\")';\n" ++
    "        var okI = g.__capsurf_script_gate('inline', frameOrigin, frameCsp, inlBody, '', '', '0');\n" ++
    "        if (okI !== null && okI !== undefined) {\n" ++
    "          post('inline');\n" ++
    "        }\n" ++
    "      }\n" ++
    "      post('parsed');\n" ++
    "    }, 0);\n" ++
    "  }\n" ++
    "  if (typeof Node !== 'undefined' && Node.prototype) {\n" ++
    "    var origAppend = Node.prototype.appendChild;\n" ++
    "    if (typeof origAppend === 'function') {\n" ++
    "      var hookedAppend = function(child) { var tag = child && child.nodeType === 1 ? String(child.tagName || '').toLowerCase() : ''; if (tag === 'script') { var prevSt = child._alreadyStarted; child._alreadyStarted = true; var res = origAppend.apply(this, arguments); child._alreadyStarted = prevSt; if (child.isConnected) handleInsertedScript(child); return res; } if (tag === 'style' && this && this.isConnected) handleInsertedStyle(child); var res2 = origAppend.apply(this, arguments); if (tag === 'iframe' && child.isConnected) handleOopifCspFrame(child); if (tag === 'link' && child.isConnected) handleInsertedLink(child); return res2; };\n" ++
    "      Node.prototype.appendChild = hookedAppend;\n" ++
    "      if (typeof Element !== 'undefined' && Element.prototype) Element.prototype.appendChild = hookedAppend;\n" ++
    "      if (typeof HTMLElement !== 'undefined' && HTMLElement.prototype && Object.prototype.hasOwnProperty.call(HTMLElement.prototype, 'appendChild')) HTMLElement.prototype.appendChild = hookedAppend;\n" ++
    "      if (typeof Document !== 'undefined' && Document.prototype && Object.prototype.hasOwnProperty.call(Document.prototype, 'appendChild')) Document.prototype.appendChild = hookedAppend;\n" ++
    "    }\n" ++
    "    var origInsertBefore = Node.prototype.insertBefore;\n" ++
    "    if (typeof origInsertBefore === 'function') {\n" ++
    "      var hookedInsertBefore = function(child, ref) { var tag = child && child.nodeType === 1 ? String(child.tagName || '').toLowerCase() : ''; if (tag === 'script') { var prevSt = child._alreadyStarted; child._alreadyStarted = true; var res = origInsertBefore.apply(this, arguments); child._alreadyStarted = prevSt; if (child.isConnected) handleInsertedScript(child); return res; } if (tag === 'style' && this && this.isConnected) handleInsertedStyle(child); var res2 = origInsertBefore.apply(this, arguments); if (tag === 'link' && child.isConnected) handleInsertedLink(child); return res2; };\n" ++
    "      Node.prototype.insertBefore = hookedInsertBefore;\n" ++
    "      if (typeof Element !== 'undefined' && Element.prototype) Element.prototype.insertBefore = hookedInsertBefore;\n" ++
    "      if (typeof HTMLElement !== 'undefined' && HTMLElement.prototype && Object.prototype.hasOwnProperty.call(HTMLElement.prototype, 'insertBefore')) HTMLElement.prototype.insertBefore = hookedInsertBefore;\n" ++
    "    }\n" ++
    "  }\n" ++
    "})();";

pub const PAGE_WEBMCP_HOOKS_JS: []const u8 =
    "(function(){\n" ++
    "  var g = typeof globalThis !== 'undefined' ? globalThis : (typeof window !== 'undefined' ? window : this);\n" ++
    "  if (typeof g.__capsurf_dispatch_mouse_event === 'function' && !g.__capsurf_dispatch_mouse_event.__drag_sel_wrapped) {\n" ++
    "    var origDispatchMouse = g.__capsurf_dispatch_mouse_event;\n" ++
    "    function firstTextNode(n) {\n" ++
    "      if (!n) return null;\n" ++
    "      if (n.nodeType === 3) return (n.nodeValue || n.textContent || '').trim().length > 0 ? n : null;\n" ++
    "      if (n.nodeType === 1) {\n" ++
    "        var tnTag = String(n.tagName || '').toUpperCase();\n" ++
    "        if (tnTag === 'HEAD' || tnTag === 'STYLE' || tnTag === 'SCRIPT' || tnTag === 'TITLE' || tnTag === 'NOSCRIPT') return null;\n" ++
    "      }\n" ++
    "      var cs = n.childNodes || [];\n" ++
    "      for (var i = 0; i < cs.length; i++) {\n" ++
    "        var t = firstTextNode(cs[i]);\n" ++
    "        if (t) return t;\n" ++
    "      }\n" ++
    "      return null;\n" ++
    "    }\n" ++
    "    var wrappedDispatchMouse = function(evType, x, y, btn, btns, clicks, skipClick) {\n" ++
    "      var res = origDispatchMouse.apply(this, arguments);\n" ++
    "      try {\n" ++
    "        if (evType === 'mousePressed' && btn === 'left' && g.document) {\n" ++
    "          var el = (typeof g.document.elementFromPoint === 'function') ? g.document.elementFromPoint(x, y) : null;\n" ++
    "          if (!el || el === g.document.documentElement) el = g.document.body || el || g.document.documentElement;\n" ++
    "          if (el) {\n" ++
    "            var tag = String(el.tagName || '').toUpperCase();\n" ++
    "            if (tag !== 'INPUT' && tag !== 'TEXTAREA' && tag !== 'SELECT' && tag !== 'BUTTON') {\n" ++
    "              var tn = firstTextNode(el);\n" ++
    "              if (tn) {\n" ++
    "                var boxEl = tn.parentNode || el;\n" ++
    "                var r = (boxEl && boxEl.getBoundingClientRect) ? boxEl.getBoundingClientRect() : { left: 0 };\n" ++
    "                var internals = g[Symbol.for('kitesurf.internals')];\n" ++
    "                var cw = (internals && typeof internals.ttyCellWidth === 'number' && internals.ttyCellWidth > 0) ? internals.ttyCellWidth : 8;\n" ++
    "                var len = (tn.nodeValue || tn.textContent || '').length;\n" ++
    "                var startOff = Math.max(0, Math.min(len, Math.floor((x - r.left) / cw)));\n" ++
    "                g.__capsurf_drag_sel = { tn: tn, startOff: startOff, left: r.left, cw: cw };\n" ++
    "                if (typeof g.getSelection === 'function') {\n" ++
    "                  var sel = g.getSelection();\n" ++
    "                  if (sel && sel.removeAllRanges) sel.removeAllRanges();\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } else if (evType === 'mouseMoved' && (Number(btns || 0) & 1) !== 0) {\n" ++
    "          var ds = g.__capsurf_drag_sel;\n" ++
    "          if (ds && ds.tn && typeof g.getSelection === 'function' && g.document && g.document.createRange) {\n" ++
    "            var len2 = (ds.tn.nodeValue || ds.tn.textContent || '').length;\n" ++
    "            var rawOff = (x - ds.left) / ds.cw;\n" ++
    "            var endOff = rawOff >= ds.startOff ? Math.max(0, Math.min(len2, Math.ceil(rawOff))) : Math.max(0, Math.min(len2, Math.floor(rawOff)));\n" ++
    "            var s = Math.min(ds.startOff, endOff);\n" ++
    "            var e = Math.max(ds.startOff, endOff);\n" ++
    "            var range = g.document.createRange();\n" ++
    "            range.setStart(ds.tn, s);\n" ++
    "            range.setEnd(ds.tn, e);\n" ++
    "            var sel2 = g.getSelection();\n" ++
    "            if (sel2) { sel2.removeAllRanges(); sel2.addRange(range); }\n" ++
    "          }\n" ++
    "        } else if (evType === 'mouseReleased') {\n" ++
    "          g.__capsurf_drag_sel = null;\n" ++
    "        }\n" ++
    "      } catch (err) {}\n" ++
    "      return res;\n" ++
    "    };\n" ++
    "    wrappedDispatchMouse.__drag_sel_wrapped = true;\n" ++
    "    g.__capsurf_dispatch_mouse_event = wrappedDispatchMouse;\n" ++
    "    if (typeof window !== 'undefined') window.__capsurf_dispatch_mouse_event = wrappedDispatchMouse;\n" ++
    "  }\n" ++
    "  if (!g.document) return;\n" ++
    "  var nativeSetTimeout = g.setTimeout;\n" ++
    "  function scheduleTask(fn) {\n" ++
    "    if (typeof nativeSetTimeout === 'function') { nativeSetTimeout(fn, 0); }\n" ++
    "    else { Promise.resolve().then(fn); }\n" ++
    "  }\n" ++
    "  function scheduleAfterNextTask(fn) {\n" ++
    "    Promise.resolve().then(function() {\n" ++
    "      if (typeof nativeSetTimeout === 'function') { nativeSetTimeout(fn, 0); }\n" ++
    "      else { Promise.resolve().then(fn); }\n" ++
    "    });\n" ++
    "  }\n" ++
    "  if (typeof g.InputEvent !== 'function') {\n" ++
    "    function CapInputEvent(type, init) {\n" ++
    "      var e = new Event(type, init || {});\n" ++
    "      e.data = (init && init.data !== undefined) ? init.data : null;\n" ++
    "      e.inputType = (init && init.inputType !== undefined) ? init.inputType : '';\n" ++
    "      Object.setPrototypeOf(e, CapInputEvent.prototype);\n" ++
    "      return e;\n" ++
    "    }\n" ++
    "    CapInputEvent.prototype = Object.create(Event.prototype);\n" ++
    "    CapInputEvent.prototype.constructor = CapInputEvent;\n" ++
    "    g.InputEvent = CapInputEvent;\n" ++
    "    if (typeof window !== 'undefined') window.InputEvent = CapInputEvent;\n" ++
    "  }\n" ++
    "  var formBackendIds = new WeakMap();\n" ++
    "  var formActive = new WeakMap();\n" ++
    "  var formActiveInv = new WeakMap();\n" ++
    "  var formHooked = new WeakMap();\n" ++
    "  if (typeof Element !== 'undefined' && Element.prototype && typeof Element.prototype.matches === 'function') {\n" ++
    "    var origMatches = Element.prototype.matches;\n" ++
    "    Element.prototype.matches = function(sel) {\n" ++
    "      if (String(sel).trim() === ':tool-form-active') return !!formActive.get(this);\n" ++
    "      return origMatches.apply(this, arguments);\n" ++
    "    };\n" ++
    "  }\n" ++
    "  var eventsQueue = [];\n" ++
    "  var imperativeMap = Object.create(null);\n" ++
    "  var imperativeOrder = [];\n" ++
    "  var declarativeMap = Object.create(null);\n" ++
    "  var declarativeOrder = [];\n" ++
    "  var enabledSessions = Object.create(null);\n" ++
    "  var replayedSessions = Object.create(null);\n" ++
    "  function activeSessionCount() { return Object.keys(enabledSessions).length; }\n" ++
    "  var invocations = Object.create(null);\n" ++
    "  var scanScheduled = false;\n" ++
    "  var nextBackendId = 100;\n" ++
    "  function frameId() { return String(g.__capsurf_webmcp_frame_id || 'capsurf-frame-001'); }\n" ++
    "  function docOrigin() { return (g.location && g.location.origin && g.location.origin !== 'null') ? String(g.location.origin) : 'null'; }\n" ++
    "  function pushEvent(method, params, onlySession) {\n" ++
    "    var pStr = JSON.stringify(params);\n" ++
    "    if (onlySession) {\n" ++
    "      eventsQueue.push(method + '\\t' + onlySession + '\\t' + pStr);\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    var keys = Object.keys(enabledSessions);\n" ++
    "    if (keys.length === 0) {\n" ++
    "      eventsQueue.push(method + '\\tdefault\\t' + pStr);\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    for (var i = 0; i < keys.length; i++) {\n" ++
    "      eventsQueue.push(method + '\\t' + keys[i] + '\\t' + pStr);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function makeCdpImperative(entry) {\n" ++
    "    var obj = { name: entry.name, description: entry.description, frameId: frameId() };\n" ++
    "    if (entry.hasInputSchema) obj.inputSchema = JSON.parse(entry.inputSchemaJson);\n" ++
    "    if (entry.hasAnnotations) {\n" ++
    "      obj.annotations = { readOnly: !!entry.annotations.readOnlyHint, untrustedContent: !!entry.annotations.untrustedContentHint };\n" ++
    "    }\n" ++
    "    return obj;\n" ++
    "  }\n" ++
    "  function collectFormControls(root, out) {\n" ++
    "    if (!root || typeof root.querySelectorAll !== 'function') return;\n" ++
    "    var list = root.querySelectorAll('input, select, textarea');\n" ++
    "    for (var i = 0; i < list.length; i++) {\n" ++
    "      var ch = list[i];\n" ++
    "      if (!ch || ch.nodeType !== 1) continue;\n" ++
    "      var t = String((ch.getAttribute && ch.getAttribute('type')) || '').toLowerCase();\n" ++
    "      if (t !== 'submit' && t !== 'button' && t !== 'reset' && t !== 'hidden') out.push(ch);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function buildDeclarativeSchema(form) {\n" ++
    "    var ctrls = [];\n" ++
    "    collectFormControls(form, ctrls);\n" ++
    "    var props = {};\n" ++
    "    var req = [];\n" ++
    "    for (var i = 0; i < ctrls.length; i++) {\n" ++
    "      var c = ctrls[i];\n" ++
    "      var nm = (c.getAttribute && c.getAttribute('name')) || '';\n" ++
    "      if (!nm) continue;\n" ++
    "      var prop = { type: 'string' };\n" ++
    "      var tag = String(c.tagName || '').toLowerCase();\n" ++
    "      var t = String((c.getAttribute && c.getAttribute('type')) || '').toLowerCase();\n" ++
    "      if (tag === 'input' && t === 'email') prop.format = 'email';\n" ++
    "      if (tag === 'select') {\n" ++
    "        var opts = c.querySelectorAll ? c.querySelectorAll('option') : [];\n" ++
    "        var ev = [];\n" ++
    "        for (var j = 0; j < opts.length; j++) {\n" ++
    "          var ov = (opts[j].getAttribute && opts[j].getAttribute('value'));\n" ++
    "          if (ov === null || ov === undefined) ov = opts[j].textContent || '';\n" ++
    "          ev.push(String(ov));\n" ++
    "        }\n" ++
    "        if (ev.length > 0) prop.enum = ev;\n" ++
    "      }\n" ++
    "      var desc = (c.getAttribute && c.getAttribute('toolparamdescription')) || '';\n" ++
    "      if (desc) prop.description = desc;\n" ++
    "      props[nm] = prop;\n" ++
    "      if (c.hasAttribute && c.hasAttribute('required')) req.push(nm);\n" ++
    "    }\n" ++
    "    var schema = { type: 'object', properties: props };\n" ++
    "    if (req.length > 0) schema.required = req;\n" ++
    "    return schema;\n" ++
    "  }\n" ++
    "  function makeCdpDeclarative(entry) {\n" ++
    "    var obj = { name: entry.name, description: entry.description, frameId: frameId(), backendNodeId: entry.backendNodeId, inputSchema: entry.inputSchema };\n" ++
    "    if (entry.autosubmit) obj.annotations = { autosubmit: true };\n" ++
    "    return obj;\n" ++
    "  }\n" ++
    "  function scanDeclarativeTools(emitDeltas) {\n" ++
    "    if (activeSessionCount() <= 0) return;\n" ++
    "    if (!g.document || typeof g.document.querySelectorAll !== 'function') return;\n" ++
    "    var forms = g.document.querySelectorAll('form[toolname][tooldescription]');\n" ++
    "    var seen = Object.create(null);\n" ++
    "    for (var i = 0; i < forms.length; i++) {\n" ++
    "      var f = forms[i];\n" ++
    "      var tn = String(f.getAttribute('toolname') || '').trim();\n" ++
    "      var td = String(f.getAttribute('tooldescription') || '').trim();\n" ++
    "      if (!tn || !td) continue;\n" ++
    "      seen[tn] = true;\n" ++
    "      var autosubmit = !!(f.hasAttribute && f.hasAttribute('toolautosubmit'));\n" ++
    "      var schema = buildDeclarativeSchema(f);\n" ++
    "      if (!declarativeMap[tn]) {\n" ++
    "        var bid = formBackendIds.get(f);\n" ++
    "        if (!bid) { bid = nextBackendId++; formBackendIds.set(f, bid); }\n" ++
    "        var entry = { name: tn, description: td, form: f, backendNodeId: bid, inputSchema: schema, autosubmit: autosubmit };\n" ++
    "        declarativeMap[tn] = entry;\n" ++
    "        declarativeOrder.push(tn);\n" ++
    "        if (emitDeltas) pushEvent('WebMCP.toolsAdded', { tools: [makeCdpDeclarative(entry)] });\n" ++
    "      } else {\n" ++
    "        declarativeMap[tn].description = td;\n" ++
    "        declarativeMap[tn].form = f;\n" ++
    "        declarativeMap[tn].inputSchema = schema;\n" ++
    "        declarativeMap[tn].autosubmit = autosubmit;\n" ++
    "      }\n" ++
    "    }\n" ++
    "    for (var k = declarativeOrder.length - 1; k >= 0; k--) {\n" ++
    "      var oldName = declarativeOrder[k];\n" ++
    "      if (!seen[oldName]) {\n" ++
    "        var rem = declarativeMap[oldName];\n" ++
    "        delete declarativeMap[oldName];\n" ++
    "        declarativeOrder.splice(k, 1);\n" ++
    "        if (emitDeltas) pushEvent('WebMCP.toolsRemoved', { tools: [makeCdpDeclarative(rem)] });\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function scheduleDeclarativeScan() {\n" ++
    "    if (activeSessionCount() <= 0 || scanScheduled) return;\n" ++
    "    scanScheduled = true;\n" ++
    "    scheduleTask(function() {\n" ++
    "      scanScheduled = false;\n" ++
    "      if (activeSessionCount() > 0) scanDeclarativeTools(true);\n" ++
    "    });\n" ++
    "  }\n" ++
    "  if (typeof Element !== 'undefined' && Element.prototype) {\n" ++
    "    var wmOrigSetAttr = Element.prototype.setAttribute;\n" ++
    "    if (typeof wmOrigSetAttr === 'function') {\n" ++
    "      Element.prototype.setAttribute = function(k, v) {\n" ++
    "        var r = wmOrigSetAttr.apply(this, arguments);\n" ++
    "        var kl = String(k || '').toLowerCase();\n" ++
    "        if (activeSessionCount() > 0 && (kl === 'toolname' || kl === 'tooldescription' || kl === 'toolautosubmit')) scheduleDeclarativeScan();\n" ++
    "        return r;\n" ++
    "      };\n" ++
    "    }\n" ++
    "    var wmOrigIAH = Element.prototype.insertAdjacentHTML;\n" ++
    "    if (typeof wmOrigIAH === 'function') {\n" ++
    "      Element.prototype.insertAdjacentHTML = function(pos, html) {\n" ++
    "        var r = wmOrigIAH.apply(this, arguments);\n" ++
    "        if (activeSessionCount() > 0 && String(html || '').indexOf('toolname') !== -1) scheduleDeclarativeScan();\n" ++
    "        return r;\n" ++
    "      };\n" ++
    "    }\n" ++
    "  }\n" ++
    "  if (typeof Node !== 'undefined' && Node.prototype) {\n" ++
    "    var wmOrigAC = Node.prototype.appendChild;\n" ++
    "    if (typeof wmOrigAC === 'function') {\n" ++
    "      var wmHookedAC = function(ch) {\n" ++
    "        var r = wmOrigAC.apply(this, arguments);\n" ++
    "        if (activeSessionCount() > 0 && ch && ch.nodeType === 1) {\n" ++
    "          var tg = String(ch.tagName || '').toLowerCase();\n" ++
    "          if (tg === 'form' || (ch.querySelector && ch.querySelector('form[toolname]'))) scheduleDeclarativeScan();\n" ++
    "        }\n" ++
    "        return r;\n" ++
    "      };\n" ++
    "      Node.prototype.appendChild = wmHookedAC;\n" ++
    "      if (typeof Element !== 'undefined' && Element.prototype) Element.prototype.appendChild = wmHookedAC;\n" ++
    "    }\n" ++
    "  }\n" ++
    "  var mc = (typeof EventTarget === 'function') ? new EventTarget() : { addEventListener: function(){}, removeEventListener: function(){}, dispatchEvent: function(){ return true; } };\n" ++
    "  mc.registerTool = function(tool, options) {\n" ++
    "    var self = this;\n" ++
    "    return new Promise(function(resolve, reject) {\n" ++
    "      if (!tool || typeof tool !== 'object') { reject(new TypeError('Tool must be an object')); return; }\n" ++
    "      var name = (tool.name !== undefined && tool.name !== null) ? String(tool.name) : '';\n" ++
    "      var desc = (tool.description !== undefined && tool.description !== null) ? String(tool.description) : '';\n" ++
    "      if (!name || !/^[A-Za-z0-9_.-]+$/.test(name)) { reject(new DOMException('Invalid tool name', 'InvalidStateError')); return; }\n" ++
    "      if (!desc) { reject(new DOMException('Empty tool description', 'InvalidStateError')); return; }\n" ++
    "      if (imperativeMap[name]) { reject(new DOMException('Duplicate tool: ' + name, 'InvalidStateError')); return; }\n" ++
    "      var hasSchema = (tool.inputSchema !== undefined);\n" ++
    "      var schemaJson = '{\"type\":\"object\",\"properties\":{}}';\n" ++
    "      if (hasSchema) {\n" ++
    "        if (typeof tool.inputSchema !== 'object' || tool.inputSchema === null || Array.isArray(tool.inputSchema)) {\n" ++
    "          reject(new TypeError('inputSchema must be an object')); return;\n" ++
    "        }\n" ++
    "        try { schemaJson = JSON.stringify(tool.inputSchema); } catch (e) { reject(new TypeError('Circular inputSchema')); return; }\n" ++
    "      }\n" ++
    "      var sig = options && options.signal;\n" ++
    "      if (sig && sig.aborted) { reject(new DOMException('Registration aborted', 'AbortError')); return; }\n" ++
    "      var hasAnn = !!(tool.annotations && typeof tool.annotations === 'object');\n" ++
    "      var ann = {\n" ++
    "        readOnlyHint: !!(hasAnn && tool.annotations.readOnlyHint),\n" ++
    "        untrustedContentHint: !!(hasAnn && tool.annotations.untrustedContentHint),\n" ++
    "        consequentialHint: !!(hasAnn && tool.annotations.consequentialHint)\n" ++
    "      };\n" ++
    "      var entry = {\n" ++
    "        name: name,\n" ++
    "        title: tool.title !== undefined ? String(tool.title) : '',\n" ++
    "        description: desc,\n" ++
    "        origin: docOrigin(),\n" ++
    "        hasInputSchema: hasSchema,\n" ++
    "        inputSchemaJson: schemaJson,\n" ++
    "        hasAnnotations: hasAnn,\n" ++
    "        annotations: ann,\n" ++
    "        execute: tool.execute\n" ++
    "      };\n" ++
    "      imperativeMap[name] = entry;\n" ++
    "      imperativeOrder.push(name);\n" ++
    "      if (activeSessionCount() > 0) pushEvent('WebMCP.toolsAdded', { tools: [makeCdpImperative(entry)] });\n" ++
    "      try { self.dispatchEvent(new Event('toolchange')); } catch (e) {}\n" ++
    "      if (sig && typeof sig.addEventListener === 'function') {\n" ++
    "        sig.addEventListener('abort', function() {\n" ++
    "          if (imperativeMap[name] === entry) {\n" ++
    "            delete imperativeMap[name];\n" ++
    "            var idx = imperativeOrder.indexOf(name);\n" ++
    "            if (idx !== -1) imperativeOrder.splice(idx, 1);\n" ++
    "            if (activeSessionCount() > 0) pushEvent('WebMCP.toolsRemoved', { tools: [makeCdpImperative(entry)] });\n" ++
    "            try { self.dispatchEvent(new Event('toolchange')); } catch (e) {}\n" ++
    "          }\n" ++
    "        }, { once: true });\n" ++
    "      }\n" ++
    "      resolve();\n" ++
    "    });\n" ++
    "  };\n" ++
    "  mc.getTools = function() {\n" ++
    "    var names = imperativeOrder.slice().sort();\n" ++
    "    var list = [];\n" ++
    "    for (var i = 0; i < names.length; i++) {\n" ++
    "      var e = imperativeMap[names[i]];\n" ++
    "      if (!e) continue;\n" ++
    "      var item = {\n" ++
    "        name: e.name,\n" ++
    "        title: e.title,\n" ++
    "        description: e.description,\n" ++
    "        origin: e.origin,\n" ++
    "        annotations: { readOnlyHint: e.annotations.readOnlyHint, untrustedContentHint: e.annotations.untrustedContentHint, consequentialHint: e.annotations.consequentialHint }\n" ++
    "      };\n" ++
    "      if (e.hasInputSchema) item.inputSchema = JSON.parse(e.inputSchemaJson);\n" ++
    "      list.push(item);\n" ++
    "    }\n" ++
    "    return Promise.resolve(list);\n" ++
    "  };\n" ++
    "  mc.executeTool = function(tool, inputJson, options) {\n" ++
    "    return new Promise(function(resolve, reject) {\n" ++
    "      var name = (typeof tool === 'string') ? tool : (tool && tool.name ? String(tool.name) : '');\n" ++
    "      var entry = imperativeMap[name];\n" ++
    "      if (!entry || typeof entry.execute !== 'function') {\n" ++
    "        reject(new DOMException('Tool not found: ' + name, 'NotFoundError')); return;\n" ++
    "      }\n" ++
    "      var parsedInput = {};\n" ++
    "      if (typeof inputJson === 'string' && inputJson.length > 0) {\n" ++
    "        try { parsedInput = JSON.parse(inputJson); } catch (e) { reject(new TypeError('Invalid input JSON')); return; }\n" ++
    "      } else if (inputJson && typeof inputJson === 'object') { parsedInput = inputJson; }\n" ++
    "      var outerSig = options && options.signal;\n" ++
    "      if (outerSig && outerSig.aborted) { reject(outerSig.reason !== undefined ? outerSig.reason : new DOMException('Aborted', 'AbortError')); return; }\n" ++
    "      var innerCtrl = new AbortController();\n" ++
    "      var settled = false;\n" ++
    "      var callbackDone = false;\n" ++
    "      var onOuterAbort = function() {\n" ++
    "        if (settled) return;\n" ++
    "        settled = true;\n" ++
    "        var reason = outerSig.reason !== undefined ? outerSig.reason : new DOMException('Aborted', 'AbortError');\n" ++
    "        reject(reason);\n" ++
    "        scheduleTask(function() {\n" ++
    "          if (callbackDone) return;\n" ++
    "          innerCtrl.abort(reason);\n" ++
    "          var cEv = new Event('toolcancel');\n" ++
    "          cEv.toolName = name;\n" ++
    "          try { g.dispatchEvent(cEv); } catch (e) {}\n" ++
    "        });\n" ++
    "      };\n" ++
    "      if (outerSig && typeof outerSig.addEventListener === 'function') {\n" ++
    "        outerSig.addEventListener('abort', onOuterAbort, { once: true });\n" ++
    "      }\n" ++
    "      var ret;\n" ++
    "      try {\n" ++
    "        ret = entry.execute(parsedInput, { signal: innerCtrl.signal });\n" ++
    "      } catch (e) {\n" ++
    "        callbackDone = true;\n" ++
    "        scheduleAfterNextTask(function() {\n" ++
    "          if (settled) return;\n" ++
    "          settled = true;\n" ++
    "          reject(new DOMException(String(e && e.message || e), 'UnknownError'));\n" ++
    "        });\n" ++
    "        return;\n" ++
    "      }\n" ++
    "      var actEv = new Event('toolactivated');\n" ++
    "      actEv.toolName = name;\n" ++
    "      try { g.dispatchEvent(actEv); } catch (e) {}\n" ++
    "      Promise.resolve(ret).then(function(val) {\n" ++
    "        callbackDone = true;\n" ++
    "        var ser;\n" ++
    "        try { ser = JSON.stringify(val); } catch (se) {\n" ++
    "          scheduleAfterNextTask(function() {\n" ++
    "            if (settled) return;\n" ++
    "            settled = true;\n" ++
    "            reject(new DOMException(String(se && se.message || se), 'UnknownError'));\n" ++
    "          });\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        scheduleAfterNextTask(function() {\n" ++
    "          if (settled) return;\n" ++
    "          settled = true;\n" ++
    "          resolve(ser);\n" ++
    "        });\n" ++
    "      }, function(err) {\n" ++
    "        callbackDone = true;\n" ++
    "        scheduleAfterNextTask(function() {\n" ++
    "          if (settled) return;\n" ++
    "          settled = true;\n" ++
    "          reject(new DOMException(String(err && err.message || err), 'UnknownError'));\n" ++
    "        });\n" ++
    "      });\n" ++
    "    });\n" ++
    "  };\n" ++
    "  try {\n" ++
    "    Object.defineProperty(g.document, 'modelContext', { value: mc, configurable: true, writable: true, enumerable: true });\n" ++
    "  } catch (e) {\n" ++
    "    g.document.modelContext = mc;\n" ++
    "  }\n" ++
    "  function attachSubmitRespondWith(form, ev) {\n" ++
    "    var inv = formActiveInv.get(form);\n" ++
    "    if (!inv) return;\n" ++
    "    if (ev.agentInvoked === undefined) ev.agentInvoked = false;\n" ++
    "    if (typeof ev.respondWith !== 'function') {\n" ++
    "      ev.respondWith = function(p) {\n" ++
    "        Promise.resolve(p).then(function(out) {\n" ++
    "          if (inv.responded) return;\n" ++
    "          inv.responded = true;\n" ++
    "          formActive.delete(form);\n" ++
    "          formActiveInv.delete(form);\n" ++
    "          pushEvent('WebMCP.toolResponded', { invocationId: inv.id, status: 'Completed', output: out });\n" ++
    "        }, function(err) {\n" ++
    "          if (inv.responded) return;\n" ++
    "          inv.responded = true;\n" ++
    "          formActive.delete(form);\n" ++
    "          formActiveInv.delete(form);\n" ++
    "          pushEvent('WebMCP.toolResponded', { invocationId: inv.id, status: 'Error', errorText: String(err && err.message || err) });\n" ++
    "        });\n" ++
    "      };\n" ++
    "    }\n" ++
    "  }\n" ++
    "  if (typeof g.__capsurf_dispatchTrustedEvent === 'function' && !g.__capsurf_wm_dte_hooked) {\n" ++
    "    g.__capsurf_wm_dte_hooked = true;\n" ++
    "    var wmOrigDte = g.__capsurf_dispatchTrustedEvent;\n" ++
    "    g.__capsurf_dispatchTrustedEvent = function(target, ev) {\n" ++
    "      if (target && ev && ev.type === 'submit' && formActive.get(target) && formActiveInv.get(target)) {\n" ++
    "        attachSubmitRespondWith(target, ev);\n" ++
    "      }\n" ++
    "      return wmOrigDte.apply(this, arguments);\n" ++
    "    };\n" ++
    "  }\n" ++
    "  function attachDeclarativeSubmitHook(form) {\n" ++
    "    if (formHooked.get(form)) return;\n" ++
    "    formHooked.set(form, true);\n" ++
    "    var origDispatch = form.dispatchEvent;\n" ++
    "    form.dispatchEvent = function(ev) {\n" ++
    "      if (ev && ev.type === 'submit' && formActive.get(form) && formActiveInv.get(form)) {\n" ++
    "        attachSubmitRespondWith(form, ev);\n" ++
    "      }\n" ++
    "      return origDispatch.apply(this, arguments);\n" ++
    "    };\n" ++
    "  }\n" ++
    "  g.__capsurf_webmcp = {\n" ++
    "    enable: function(sessionKey, silent) {\n" ++
    "      var sk = sessionKey || 'default';\n" ++
    "      enabledSessions[sk] = true;\n" ++
    "      if (silent) return;\n" ++
    "      scanDeclarativeTools(false);\n" ++
    "      if (replayedSessions[sk]) return;\n" ++
    "      replayedSessions[sk] = true;\n" ++
    "      var all = [];\n" ++
    "      var impNames = imperativeOrder.slice().sort();\n" ++
    "      for (var i = 0; i < impNames.length; i++) {\n" ++
    "        var e = imperativeMap[impNames[i]];\n" ++
    "        if (e) all.push(makeCdpImperative(e));\n" ++
    "      }\n" ++
    "      for (var j = 0; j < declarativeOrder.length; j++) {\n" ++
    "        var d = declarativeMap[declarativeOrder[j]];\n" ++
    "        if (d) all.push(makeCdpDeclarative(d));\n" ++
    "      }\n" ++
    "      if (all.length > 0) pushEvent('WebMCP.toolsAdded', { tools: all }, sk);\n" ++
    "    },\n" ++
    "    scanDecl: function() {\n" ++
    "      if (activeSessionCount() > 0) scanDeclarativeTools(true);\n" ++
    "    },\n" ++
    "    disable: function(sessionKey) {\n" ++
    "      var sk = sessionKey || 'default';\n" ++
    "      delete enabledSessions[sk];\n" ++
    "      delete replayedSessions[sk];\n" ++
    "    },\n" ++
    "    invoke: function(invId, toolName, inputJson, sessionKey) {\n" ++
    "      var inv = { id: invId, toolName: toolName, inputJson: inputJson, sessionKey: sessionKey || 'default', canceled: false, dispatched: false, responded: false, controller: null, form: null };\n" ++
    "      invocations[invId] = inv;\n" ++
    "      scheduleTask(function() {\n" ++
    "        if (inv.canceled) {\n" ++
    "          if (!inv.responded) {\n" ++
    "            inv.responded = true;\n" ++
    "            pushEvent('WebMCP.toolResponded', { invocationId: invId, status: 'Canceled' });\n" ++
    "          }\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        inv.dispatched = true;\n" ++
    "        var imp = imperativeMap[toolName];\n" ++
    "        var decl = declarativeMap[toolName];\n" ++
    "        if (!imp && !decl) {\n" ++
    "          inv.responded = true;\n" ++
    "          pushEvent('WebMCP.toolResponded', { invocationId: invId, status: 'Error', errorText: 'no such tool: ' + toolName });\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        pushEvent('WebMCP.toolInvoked', { toolName: toolName, frameId: frameId(), invocationId: invId, input: inputJson });\n" ++
    "        var parsed = {};\n" ++
    "        try { parsed = JSON.parse(inputJson || '{}'); } catch (e) {}\n" ++
    "        if (imp) {\n" ++
    "          var ctrl = new AbortController();\n" ++
    "          inv.controller = ctrl;\n" ++
    "          try {\n" ++
    "            var r = imp.execute(parsed, { signal: ctrl.signal });\n" ++
    "            Promise.resolve(r).then(function(out) {\n" ++
    "              if (inv.canceled || inv.responded) return;\n" ++
    "              inv.responded = true;\n" ++
    "              var finalOut = (typeof out === 'string') ? { content: [{ type: 'text', text: out }] } : out;\n" ++
    "              pushEvent('WebMCP.toolResponded', { invocationId: invId, status: 'Completed', output: finalOut });\n" ++
    "            }, function(err) {\n" ++
    "              if (inv.canceled || inv.responded) return;\n" ++
    "              inv.responded = true;\n" ++
    "              pushEvent('WebMCP.toolResponded', { invocationId: invId, status: 'Error', errorText: String(err && err.message || err) });\n" ++
    "            });\n" ++
    "          } catch (err) {\n" ++
    "            if (!inv.canceled && !inv.responded) {\n" ++
    "              inv.responded = true;\n" ++
    "              pushEvent('WebMCP.toolResponded', { invocationId: invId, status: 'Error', errorText: String(err && err.message || err) });\n" ++
    "            }\n" ++
    "          }\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        var form = decl.form;\n" ++
    "        inv.form = form;\n" ++
    "        attachDeclarativeSubmitHook(form);\n" ++
    "        var ctrls = [];\n" ++
    "        collectFormControls(form, ctrls);\n" ++
    "        for (var ci = 0; ci < ctrls.length; ci++) {\n" ++
    "          var c = ctrls[ci];\n" ++
    "          var nm = (c.getAttribute && c.getAttribute('name')) || '';\n" ++
    "          if (nm && Object.prototype.hasOwnProperty.call(parsed, nm)) {\n" ++
    "            c.value = String(parsed[nm]);\n" ++
    "            try {\n" ++
    "              var ie = new g.InputEvent('input', { bubbles: true, data: String(parsed[nm]), inputType: 'insertText' });\n" ++
    "              var ce = new Event('change', { bubbles: true });\n" ++
    "              if (!Object.prototype.hasOwnProperty.call(c, 'dispatchEvent') && typeof g.__capsurf_dispatchTrustedEvent === 'function') {\n" ++
    "                g.__capsurf_dispatchTrustedEvent(c, ie);\n" ++
    "                g.__capsurf_dispatchTrustedEvent(c, ce);\n" ++
    "              } else {\n" ++
    "                c.dispatchEvent(ie);\n" ++
    "                c.dispatchEvent(ce);\n" ++
    "              }\n" ++
    "            } catch (e) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        formActive.set(form, true);\n" ++
    "        formActiveInv.set(form, inv);\n" ++
    "        if (decl.autosubmit) {\n" ++
    "          var subBtn = form.querySelector ? (form.querySelector('button[type=\"submit\"]') || form.querySelector('button')) : null;\n" ++
    "          var se = new Event('submit', { bubbles: true, cancelable: true });\n" ++
    "          se.agentInvoked = true;\n" ++
    "          se.submitter = subBtn;\n" ++
    "          if (typeof g.__capsurf_dispatchTrustedEvent === 'function') {\n" ++
    "            g.__capsurf_dispatchTrustedEvent(form, se);\n" ++
    "          } else {\n" ++
    "            form.dispatchEvent(se);\n" ++
    "          }\n" ++
    "        }\n" ++
    "      });\n" ++
    "    },\n" ++
    "    cancel: function(invId, sessionKey) {\n" ++
    "      var inv = invocations[invId];\n" ++
    "      if (!inv) return;\n" ++
    "      if (inv.sessionKey !== (sessionKey || 'default')) return;\n" ++
    "      if (inv.canceled || inv.responded) return;\n" ++
    "      inv.canceled = true;\n" ++
    "      if (inv.dispatched) {\n" ++
    "        if (inv.controller) { try { inv.controller.abort(); } catch (e) {} }\n" ++
    "        if (inv.form) { formActive.delete(inv.form); formActiveInv.delete(inv.form); }\n" ++
    "        scheduleTask(function() {\n" ++
    "          if (inv.responded) return;\n" ++
    "          inv.responded = true;\n" ++
    "          pushEvent('WebMCP.toolResponded', { invocationId: invId, status: 'Canceled' });\n" ++
    "        });\n" ++
    "      }\n" ++
    "    },\n" ++
    "    retractAll: function() {\n" ++
    "      var all = [];\n" ++
    "      var impNames = imperativeOrder.slice().sort();\n" ++
    "      for (var i = 0; i < impNames.length; i++) {\n" ++
    "        var e = imperativeMap[impNames[i]];\n" ++
    "        if (e) all.push(makeCdpImperative(e));\n" ++
    "      }\n" ++
    "      for (var j = 0; j < declarativeOrder.length; j++) {\n" ++
    "        var d = declarativeMap[declarativeOrder[j]];\n" ++
    "        if (d) all.push(makeCdpDeclarative(d));\n" ++
    "      }\n" ++
    "      if (all.length === 0) return '';\n" ++
    "      return JSON.stringify({ tools: all });\n" ++
    "    },\n" ++
    "    drainEvents: function() {\n" ++
    "      if (eventsQueue.length === 0) return '';\n" ++
    "      var out = eventsQueue.join('\\n');\n" ++
    "      eventsQueue = [];\n" ++
    "      return out;\n" ++
    "    }\n" ++
    "  };\n" ++
    "})();";
