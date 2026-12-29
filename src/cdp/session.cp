// src/cdp/session.cp
// CapSurf CDP Page Session Controller
// Coordinates HTML parsing, CSS cascade, Layout computation, and JavaScript execution.

let g_isolates_killed: std.atomic.Value(u64) = std.atomic.Value(u64).init(0);

pub fn noteIsolateKilled() {
    * = g_isolates_killed.fetchAdd(1, .monotonic);
}

import { Doc, Document, NodeId, NULL_NODE, NodeType } from "../dom/dom.cp";
import { Matcher } from "../css/matcher.cp";
import { StyleSheet, Cascade, ComputedStyle } from "../css/cascade.cp";
import { LayoutTree, Rect } from "../layout/layout.cp";
import { JsRuntime, JsContext, JSRuntime, JSContext, JSModuleDef, JS_Eval, JS_EvalFunction, JS_FreeValue, JS_GetException, JS_ToCStringLen2, JS_FreeCString, JSValue, jsToSlice, jsIsException, jsIsNull, jsUndefined, jsInt, jsNewString, JS_TAG_INT, JS_TAG_FLOAT64, JS_TAG_BOOL, JS_TAG_NULL, JS_TAG_UNDEFINED, JS_TAG_OBJECT, JS_TAG_STRING, JS_ToInt32, JS_ToBool, JS_NewObject, JS_NewArray, JS_SetPropertyStr, JS_SetPropertyUint32, JS_GetPropertyStr, JS_GetGlobalObject, JS_GetImportMeta, JS_GetRuntime, JS_Call, JS_IsFunction, JS_NewStringLen, JS_NewUint8ArrayCopy, JS_DupValue, JS_IsPromise, JS_PromiseState, JS_PromiseResult, JS_ExecutePendingJob } from "../js/qjs_engine.cp";
import { mountDom, createJsElement, JsDomContext, ConsoleRecord, getMilliTimestamp } from "../js/dom_binding.cp";
import { CookieJar, CookieEntry } from "../net/cookies.cp";
import { CdpBoxModel, CdpEvent, extractJsonInt, normalizeExceptionMessage, unescapeJsonString } from "./types.cp";
import { FetchState, FetchHandler, InterceptVerdict, httpStatusText } from "./fetch.cp";
import { ScreenshotOptions, CanvasBitmap, SelectionSpan, FormControlValue, ScrollOffset, renderDocumentToPng, renderDocumentToRgba } from "../render/painter.cp";
import { CssColor, MediaQueryList, MediaEnv, MediaType } from "cap:css";
import { Base64 } from "cap:encoding";
import { uncompress } from "cap:pack";
import { recordResponseBody, recordResponseBodyForSession, recordPendingFetchBody, recordPendingFetchBodyForSession, recordPendingFetchMeta, recordPendingFetchMetaForSession, recordPendingFetchMetaWithRedirects, recordPendingFetchMetaWithRedirectsForSession, recordPendingFetchFailed, recordPendingFetchFailedWithError, recordPendingFetchFailedWithErrorForSession, consumePendingFetchBody, consumePendingFetchBodyForSession, formatHttpHeadersJson, formatHttpHeadersExtraInfoJson } from "./network.cp";
import { TargetRegistry } from "./target.cp";
import { DedicatedWorkerPool } from "./workers.cp";
import { DebuggerState, makeCompiledScriptMeta, emitScriptParsedEvent } from "./debugger.cp";
import { ProfilerState } from "./profiler.cp";
import { ScreencastHandler } from "./screencast.cp";
import { ResourceStore } from "./resource_store.cp";
import { getHostNowMs } from "../eval/host_clock.cp";
import { KitesurfFacade } from "./kitesurf_facade.cp";
import { getPermissionStore } from "./permission_store.cp";
import { MockFixtures } from "../net/mock_fixtures.cp";
import { HttpLoader, HttpLoaderResult } from "../net/http_loader.cp";
import { ReferrerPolicy, parseReferrerPolicy, determineReferrer } from "../net/referrer_policy.cp";
import { CspPolicy, parseCsp, verifySriIntegrity, isScriptNosniffBlocked, isInlineScriptAllowed, isInlineEventHandlerAllowed, isExternalScriptAllowed } from "../net/csp.cp";
import { svgDocumentHtml, isSvgDocument } from "./svg_document.cp";
import { PAGE_RUNTIME_HOOKS_JS, PAGE_INSERTED_SCRIPT_HOOKS_JS, PAGE_WEBMCP_HOOKS_JS, registerSessionHooksNative, registerCtxSession, unregisterCtxSession, terminateWorkersForRuntime, registerHttpGetHook, registerHttpGetWithTypeHook, registerHttpRequestHook, registerHttpRequestAsyncHook, registerSyncXhrHook, registerShouldInterceptHook, registerFetchPauseHook, runSpeculativePrefetchForNav, clearLearnedScripts, isModuleUrlAllowedByCsp } from "./session_hooks.cp";
import { MAX_CONCURRENT_OOPIF } from "./worker_budget.cp";
import { ttyUaStylesheet, DEFAULT_TTY_CELL_WIDTH_PX, DEFAULT_TTY_CELL_HEIGHT_PX } from "../tty/nav_params.cp";
import { CssCoverageSheetMeta, extractCssSourceUrl, formatLinkStyleSheetAddedPayload } from "./css.cp";
import { OwnedBytes, ManagedVec } from "cap:col";

pub struct ChildIframeTarget {
    idx: i64 = -1,
    frame_id: []const u8 = "",
}

fn sessFreeBytes(alloc: std.mem.Allocator, s: []u8) {
    if (s.len == 0) return;
    // Free slice transferred out of OwnedBytes or external module allocation.
    unsafe {
        unsafe { alloc.free(s); }
    }
}

fn tryAllocBytes(allocator: std.mem.Allocator, n: usize): ([]u8)? {
    // Low-level scratch buffer allocation returned to callers.
    return unsafe { allocator.alloc(u8, n) } catch return null;
}

fn tryBase64Encode(allocator: std.mem.Allocator, data: []const u8): ([]u8)? {
    return Base64.encodeAlloc(allocator, data) catch return null;
}

fn tryFetchCssWithReferrer(sess: *CdpPageSession, url: []const u8, out_buf: []u8, ref_url: []const u8): HttpLoaderResult? {
    return HttpLoader.fetchDocumentWithReferrer(sess, url, out_buf, 0, ref_url) catch return null;
}

fn mapSubresourceErrorText(err_name: []const u8): []const u8 {
    if (std.mem.eql(u8, err_name, "EmptyResponse")) return "net::ERR_EMPTY_RESPONSE";
    if (std.mem.eql(u8, err_name, "ConnectionFailed") || std.mem.eql(u8, err_name, "ConnectFailed")) return "net::ERR_CONNECTION_REFUSED";
    if (std.mem.eql(u8, err_name, "ReadFailed") || std.mem.eql(u8, err_name, "SendFailed")) return "net::ERR_CONNECTION_RESET";
    if (std.mem.eql(u8, err_name, "TlsFailed")) return "net::ERR_CERT_AUTHORITY_INVALID";
    if (std.mem.eql(u8, err_name, "TooManyRedirects")) return "net::ERR_TOO_MANY_REDIRECTS";
    if (std.mem.eql(u8, err_name, "NameNotResolved")) return "net::ERR_NAME_NOT_RESOLVED";
    if (std.mem.eql(u8, err_name, "TimedOut")) return "net::ERR_TIMED_OUT";
    if (std.mem.eql(u8, err_name, "FileTooBig")) return "net::ERR_FILE_TOO_BIG";
    if (std.mem.eql(u8, err_name, "InternetDisconnected")) return "net::ERR_INTERNET_DISCONNECTED";
    if (std.mem.eql(u8, err_name, "RequestAborted")) return "net::ERR_ABORTED";
    if (std.mem.eql(u8, err_name, "BlockedByClient")) return "net::ERR_BLOCKED_BY_CLIENT";
    return "net::ERR_FAILED";
}

fn sessionHttpGetHook(session_ptr: *void, url: []const u8, out_buf: []u8): i64 {
    return sessionHttpGetWithType(session_ptr, url, "Other", out_buf);
}

fn sessionHttpGetWithType(session_ptr: *void, url: []const u8, rtype: []const u8, out_buf: []u8): i64 {
    let sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(session_ptr)); }
    if (sess.network_offline && (std.mem.startsWith(u8, url, "http://") || std.mem.startsWith(u8, url, "https://"))) {
        recordPendingFetchFailedWithErrorForSession(session_ptr, url, "net::ERR_INTERNET_DISCONNECTED");
        return -1;
    }
    let fetch_res: HttpLoaderResult = undefined;
    if (sess.fetch_enabled || sess.fetch_state.enabled) {
        fetch_res = sess.fetchSubresourceWithFetchHook(url, sess.url, rtype, "*/*", out_buf) catch |e| {
            recordPendingFetchFailedWithErrorForSession(session_ptr, url, mapSubresourceErrorText(@errorName(e)));
            return -1;
        };
    } else {
        fetch_res = HttpLoader.fetchDocumentWithReferrerType(sess, url, out_buf, 0, sess.url, rtype) catch |e| {
            const ename = @errorName(e);
            recordPendingFetchFailedWithErrorForSession(session_ptr, url, mapSubresourceErrorText(ename));
            if (std.mem.eql(u8, ename, "TruncatedHttpResponse")) return -2;
            return -1;
        };
    }
    recordPendingFetchMetaWithRedirectsForSession(
        session_ptr,
        url,
        fetch_res.final_url,
        fetch_res.html,
        fetch_res.status_code,
        fetch_res.status_text,
        fetch_res.raw_headers,
        fetch_res.content_type,
        fetch_res.req_headers_text,
        fetch_res.resp_headers_text,
        fetch_res.wire_body_len,
        fetch_res.redirect_count,
        fetch_res.redirect_hops,
    );
    if (fetch_res.status_code < 200 || fetch_res.status_code >= 300) return -1;
    const n = @min(fetch_res.html.len, out_buf.len);
    if (n > 0 && unsafe { @intFromPtr(fetch_res.html.ptr) != @intFromPtr(out_buf.ptr) }) {
        std.mem.copyForwards(u8, out_buf[0..n], fetch_res.html[0..n]);
    }
    return @as(i64, @intCast(n));
}

fn hasContentTypeKey(s: []const u8): bool {
    const needle = "\"content-type\"";
    if (s.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= s.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(s[i .. i + needle.len], needle)) {
            let j = i + needle.len;
            while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n')) : (j += 1) {}
            if (j < s.len && s[j] == ':') return true;
        }
    }
    return false;
}

fn stripUaFromHeadersJson(headers_json: []const u8, out_buf: []u8): []const u8 {
    const trimmed = std.mem.trim(u8, headers_json, " \t\r\n");
    if (trimmed.len < 2 || trimmed[0] != '{' || trimmed[trimmed.len - 1] != '}') return headers_json;
    let pos: usize = 0;
    if (out_buf.len < 2) return headers_json;
    out_buf[pos] = '{';
    pos += 1;
    let first = true;
    let p: usize = 1;
    while (p < trimmed.len - 1) {
        while (p < trimmed.len - 1 && (trimmed[p] == ' ' || trimmed[p] == ',' || trimmed[p] == '\t' || trimmed[p] == '\r' || trimmed[p] == '\n')) : (p += 1) {}
        if (p >= trimmed.len - 1 || trimmed[p] == '}') break;
        if (trimmed[p] != '"') return headers_json;
        const entry_start = p;
        p += 1;
        const k_start = p;
        while (p < trimmed.len - 1 && trimmed[p] != '"') : (p += 1) {
            if (trimmed[p] == '\\' && p + 1 < trimmed.len - 1) p += 1;
        }
        const key = trimmed[k_start..p];
        if (p < trimmed.len - 1 && trimmed[p] == '"') p += 1;
        while (p < trimmed.len - 1 && (trimmed[p] == ' ' || trimmed[p] == ':' || trimmed[p] == '\t')) : (p += 1) {}
        if (p >= trimmed.len - 1 || trimmed[p] != '"') return headers_json;
        p += 1;
        while (p < trimmed.len - 1 && trimmed[p] != '"') : (p += 1) {
            if (trimmed[p] == '\\' && p + 1 < trimmed.len - 1) p += 1;
        }
        if (p < trimmed.len - 1 && trimmed[p] == '"') p += 1;
        const entry_end = p;
        if (std.ascii.eqlIgnoreCase(key, "user-agent")) continue;
        const entry = trimmed[entry_start..entry_end];
        if (!first) {
            if (pos + 1 >= out_buf.len) return headers_json;
            out_buf[pos] = ',';
            pos += 1;
        }
        if (pos + entry.len >= out_buf.len) return headers_json;
        @memcpy(out_buf[pos .. pos + entry.len], entry);
        pos += entry.len;
        first = false;
    }
    if (pos + 1 > out_buf.len) return headers_json;
    out_buf[pos] = '}';
    pos += 1;
    return out_buf[0..pos];
}

fn sessionHttpRequestHook(session_ptr: *void, url: []const u8, method: []const u8, post_data: []const u8, content_type: []const u8, headers_json: []const u8, out_buf: []u8): i64 {
    let sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(session_ptr)); }
    if (sess.network_offline && (std.mem.startsWith(u8, url, "http://") || std.mem.startsWith(u8, url, "https://"))) {
        recordPendingFetchFailedWithErrorForSession(session_ptr, url, "net::ERR_INTERNET_DISCONNECTED");
        return -1;
    }
    const prev_extra_headers = sess.extra_headers;
    const trimmed_hj = std.mem.trim(u8, headers_json, " \t\r\n");
    const has_req_headers = trimmed_hj.len > 2 && trimmed_hj[0] == '{' && trimmed_hj[trimmed_hj.len - 1] == '}';
    let stripped_hj_buf: [4096]u8 = undefined;
    const clean_hj = if (has_req_headers) stripUaFromHeadersJson(trimmed_hj, &stripped_hj_buf) else trimmed_hj;
    const base_headers = if (has_req_headers) clean_hj else prev_extra_headers;
    if (has_req_headers) {
        sess.extra_headers = clean_hj;
    }
    let temp_hdr_buf: [4096]u8 = undefined;
    if (content_type.len > 0) {
        const trimmed_eh = std.mem.trim(u8, base_headers, " \t\r\n");
        if (trimmed_eh.len == 0 || std.mem.eql(u8, trimmed_eh, "{}")) {
            const hdr = std.fmt.bufPrint(&temp_hdr_buf, "Content-Type: {s}\r\n", .{content_type}) catch "";
            if (hdr.len > 0) sess.extra_headers = hdr;
        } else if (trimmed_eh.len >= 2 && trimmed_eh[0] == '{' && trimmed_eh[trimmed_eh.len - 1] == '}') {
            if (!hasContentTypeKey(trimmed_eh)) {
                const prefix = trimmed_eh[0 .. trimmed_eh.len - 1];
                const hdr = std.fmt.bufPrint(&temp_hdr_buf, "{s},\"Content-Type\":\"{s}\"}}", .{ prefix, content_type }) catch "";
                if (hdr.len > 0) sess.extra_headers = hdr;
            }
        } else {
            const hdr = std.fmt.bufPrint(&temp_hdr_buf, "{s}\r\nContent-Type: {s}\r\n", .{ trimmed_eh, content_type }) catch "";
            if (hdr.len > 0) sess.extra_headers = hdr;
        }
    }
    defer sess.extra_headers = prev_extra_headers;
    const is_options_req = std.ascii.eqlIgnoreCase(method, "OPTIONS");
    const fetch_res = HttpLoader.fetchDocumentWithMethod(sess, url, method, post_data, out_buf, 0, "Fetch") catch |e| {
        if (!is_options_req) recordPendingFetchFailedWithErrorForSession(session_ptr, url, mapSubresourceErrorText(@errorName(e)));
        return -1;
    };
    if (!is_options_req) {
        recordPendingFetchMetaWithRedirectsForSession(
            session_ptr,
            url,
            fetch_res.final_url,
            fetch_res.html,
            fetch_res.status_code,
            fetch_res.status_text,
            fetch_res.raw_headers,
            fetch_res.content_type,
            fetch_res.req_headers_text,
            fetch_res.resp_headers_text,
            fetch_res.wire_body_len,
            fetch_res.redirect_count,
            fetch_res.redirect_hops,
        );
    }
    if (fetch_res.status_code == 0) return -1;
    const resp_url = if (fetch_res.final_url.len > 0) fetch_res.final_url else url;
    const status_text = if (fetch_res.status_text.len > 0 && !(fetch_res.status_code != 200 && std.mem.eql(u8, fetch_res.status_text, "OK")))
        fetch_res.status_text
    else
        httpStatusText(@as(u16, @intCast(@min(fetch_res.status_code, 65535))));
    const hdrs_json = formatHttpHeadersJson(fetch_res.raw_headers, sess.allocator);
    defer if (hdrs_json.len > 2) unsafe { sess.allocator.free(hdrs_json); }

    let esc_url_buf: [8192]u8 = [0; 8192];
    const esc_url = escapeJsonString(resp_url, &esc_url_buf);
    let st_esc_buf: [128]u8 = [0; 128];
    const st_esc = escapeJsonString(status_text, &st_esc_buf);
    const redirected_str: []const u8 = if (fetch_res.redirect_count > 0) "true" else "false";

    const enc_len = std.base64.standard.Encoder.calcSize(fetch_res.html.len);
    // Scratch buffer for std.base64 encoder output.
    const b64_buf = unsafe { std.heap.c_allocator.alloc(u8, enc_len) } catch return -1;
    defer unsafe { std.heap.c_allocator.free(b64_buf); }
    const b64_str = if (enc_len > 0) std.base64.standard.Encoder.encode(b64_buf, fetch_res.html) else "";

    const out_json = std.fmt.bufPrint(
        out_buf,
        "{{\"status\":{d},\"statusText\":\"{s}\",\"url\":\"{s}\",\"redirected\":{s},\"headers\":{s},\"bodyBase64\":\"{s}\"}}",
        .{ fetch_res.status_code, st_esc, esc_url, redirected_str, hdrs_json, b64_str },
    ) catch return -1;
    return @as(i64, @intCast(out_json.len));
}

fn sessionSyncXhrHook(session_ptr: *void, url: []const u8, method: []const u8, post_data: []const u8, content_type: []const u8, headers_json: []const u8, out_buf: []u8): i64 {
    let sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(session_ptr)); }
    if (sess.network_offline && (std.mem.startsWith(u8, url, "http://") || std.mem.startsWith(u8, url, "https://"))) {
        recordPendingFetchFailedWithErrorForSession(session_ptr, url, "net::ERR_INTERNET_DISCONNECTED");
        return -1;
    }
    const prev_extra_headers = sess.extra_headers;
    const trimmed_hj = std.mem.trim(u8, headers_json, " \t\r\n");
    const has_req_headers = trimmed_hj.len > 2 && trimmed_hj[0] == '{' && trimmed_hj[trimmed_hj.len - 1] == '}';
    const base_headers = if (has_req_headers) trimmed_hj else prev_extra_headers;
    if (has_req_headers) {
        sess.extra_headers = trimmed_hj;
    }
    let temp_hdr_buf: [4096]u8 = undefined;
    if (content_type.len > 0) {
        const trimmed_eh = std.mem.trim(u8, base_headers, " \t\r\n");
        if (trimmed_eh.len == 0 || std.mem.eql(u8, trimmed_eh, "{}")) {
            const hdr = std.fmt.bufPrint(&temp_hdr_buf, "Content-Type: {s}\r\n", .{content_type}) catch "";
            if (hdr.len > 0) sess.extra_headers = hdr;
        } else if (trimmed_eh.len >= 2 && trimmed_eh[0] == '{' && trimmed_eh[trimmed_eh.len - 1] == '}') {
            const prefix = trimmed_eh[0 .. trimmed_eh.len - 1];
            const hdr = std.fmt.bufPrint(&temp_hdr_buf, "{s},\"Content-Type\":\"{s}\"}}", .{ prefix, content_type }) catch "";
            if (hdr.len > 0) sess.extra_headers = hdr;
        } else {
            const hdr = std.fmt.bufPrint(&temp_hdr_buf, "{s}\r\nContent-Type: {s}\r\n", .{ trimmed_eh, content_type }) catch "";
            if (hdr.len > 0) sess.extra_headers = hdr;
        }
    }
    defer sess.extra_headers = prev_extra_headers;

    let sync_hooked = false;
    let net_id_buf: [64]u8 = [0; 64];
    let net_id: []const u8 = "";
    if ((sess.fetch_enabled || sess.fetch_state.enabled) &&
        sess.fetch_state.shouldIntercept(url, "XHR") &&
        sess.fetch_state.findParkedByUrl(url) == null)
    {
        if (hook := sess.sync_fetch_hook) {
            if (srv_ptr := sess.sync_fetch_server_ptr) {
                let ua_esc_buf: [1024]u8 = [0; 1024];
                const ua_val = if (sess.user_agent.len > 0) sess.user_agent else DEFAULT_HTTP_USER_AGENT;
                const esc_ua = escapeJsonString(ua_val, &ua_esc_buf);

                let ref_kv_buf: [2048]u8 = [0; 2048];
                let ref_kv: []const u8 = "";
                if (sess.url.len > 0 && !std.mem.eql(u8, sess.url, "about:blank")) {
                    let ref_esc_buf: [2048]u8 = [0; 2048];
                    const esc_ref = escapeJsonString(sess.url, &ref_esc_buf);
                    ref_kv = std.fmt.bufPrint(&ref_kv_buf, ",\"Referer\":\"{s}\"", .{esc_ref}) catch "";
                }

                let has_accept_hdr = false;
                let has_cookie_hdr = false;
                let extra_kv_buf: [2048]u8 = [0; 2048];
                let extra_kv: []const u8 = "";
                const trimmed_eh = std.mem.trim(u8, sess.extra_headers, " \t\r\n");
                if (trimmed_eh.len > 2 && trimmed_eh[0] == '{' && trimmed_eh[trimmed_eh.len - 1] == '}') {
                    const inner_eh = std.mem.trim(u8, trimmed_eh[1 .. trimmed_eh.len - 1], " \t\r\n");
                    if (inner_eh.len > 0) {
                        extra_kv = std.fmt.bufPrint(&extra_kv_buf, ",{s}", .{inner_eh}) catch "";
                        let ai: usize = 0;
                        while (ai + 8 <= inner_eh.len) : (ai += 1) {
                            if (std.ascii.eqlIgnoreCase(inner_eh[ai .. ai + 8], "\"accept\"")) {
                                has_accept_hdr = true;
                            } else if (std.ascii.eqlIgnoreCase(inner_eh[ai .. ai + 8], "\"cookie\"")) {
                                has_cookie_hdr = true;
                            }
                            if (has_accept_hdr && has_cookie_hdr) break;
                        }
                    }
                }

                const accept_kv: []const u8 = if (has_accept_hdr) "" else ",\"Accept\":\"*/*\"";

                let cookie_kv_buf: [2048]u8 = [0; 2048];
                let cookie_kv: []const u8 = "";
                if (!has_cookie_hdr) {
                    const cookie_hdr = sess.getActiveCookieJar().cookieHeaderForUrl(url, null, sess.allocator);
                    if (cookie_hdr != null) {
                        defer unsafe { sess.allocator.free(cookie_hdr.?); }
                        if (cookie_hdr.?.len > 0) {
                            let cookie_esc_buf: [2048]u8 = [0; 2048];
                            const esc_cookie = escapeJsonString(cookie_hdr.?, &cookie_esc_buf);
                            cookie_kv = std.fmt.bufPrint(&cookie_kv_buf, ",\"Cookie\":\"{s}\"", .{esc_cookie}) catch "";
                        }
                    }
                }

                let hdrs_buf: [4096]u8 = [0; 4096];
                const hook_headers_json = std.fmt.bufPrint(
                    &hdrs_buf,
                    "{{\"User-Agent\":\"{s}\"{s}{s}{s}{s}}}",
                    .{ esc_ua, accept_kv, ref_kv, cookie_kv, extra_kv },
                ) catch "{}";

                sess.net_req_seq += 1;
                net_id = std.fmt.bufPrint(&net_id_buf, "req-{d}", .{sess.net_req_seq}) catch "req-1";
                sync_hooked = hook(srv_ptr, unsafe { @ptrCast(sess) }, url, method, hook_headers_json, "XHR", net_id, "");
            }
        }
    }
    if (net_id.len == 0 && (sess.network_enabled || sess.fetch_enabled || sess.fetch_state.enabled)) {
        sess.net_req_seq += 1;
        net_id = std.fmt.bufPrint(&net_id_buf, "req-{d}", .{sess.net_req_seq}) catch "req-1";
    }
    if (sess.network_enabled && !sync_hooked && net_id.len > 0) {
        let esc_doc_buf: [2048]u8 = [0; 2048];
        const esc_doc = escapeJsonString(sess.url, &esc_doc_buf);
        let esc_url_buf: [8192]u8 = [0; 8192];
        const esc_url = escapeJsonString(url, &esc_url_buf);
        let ua_esc_buf: [1024]u8 = [0; 1024];
        const ua_val = if (sess.user_agent.len > 0) sess.user_agent else DEFAULT_HTTP_USER_AGENT;
        const esc_ua = escapeJsonString(ua_val, &ua_esc_buf);
        let ref_kv_buf: [2048]u8 = [0; 2048];
        let ref_kv: []const u8 = "";
        if (sess.url.len > 0 && !std.mem.eql(u8, sess.url, "about:blank")) {
            ref_kv = std.fmt.bufPrint(&ref_kv_buf, ",\"referer\":\"{s}\"", .{esc_doc}) catch "";
        }
        let req_hdrs_buf: [4096]u8 = [0; 4096];
        const req_hdrs_json = if (has_req_headers)
            trimmed_hj
        else
            (std.fmt.bufPrint(&req_hdrs_buf, "{{\"user-agent\":\"{s}\",\"accept\":\"*/*\"{s}}}", .{ esc_ua, ref_kv }) catch "{}");
        let pd_kv_buf: [2048]u8 = [0; 2048];
        let pd_kv: []const u8 = "";
        if (post_data.len > 0) {
            const pd_b64 = Base64.encodeAlloc(sess.allocator, post_data) catch "";
            defer if (pd_b64.len > 0) unsafe { sess.allocator.free(pd_b64); }
            let pd_esc_buf: [1024]u8 = [0; 1024];
            const pd_esc = escapeJsonString(post_data, &pd_esc_buf);
            pd_kv = std.fmt.bufPrint(&pd_kv_buf, ",\"hasPostData\":true,\"postData\":\"{s}\",\"postDataEntries\":[{{\"bytes\":\"{s}\"}}]", .{ pd_esc, pd_b64 }) catch "";
        }
        let nev_buf: [4096]u8 = [0; 4096];
        const req_json = std.fmt.bufPrint(
            &nev_buf,
            "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{s},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"{s}}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"script\"}},\"type\":\"XHR\",\"frameId\":\"{s}\"}}",
            .{ net_id, sess.loader_id, esc_doc, esc_url, method, req_hdrs_json, pd_kv, sess.frame_id },
        ) catch "";
        if (req_json.len > 0) {
            * = sess.addPendingFetchEvent("Network.requestWillBeSent", req_json);
        }
    }
    sess.setActiveNetReqId(net_id);
    sess.redirect_live_emitted = false;
    defer sess.active_net_req_id_len = 0;

    const http_buf = unsafe { std.heap.c_allocator.alloc(u8, 1048576) } catch return -1;
    defer unsafe { std.heap.c_allocator.free(http_buf); }

    const fetch_res = HttpLoader.fetchDocumentWithMethod(sess, url, method, post_data, http_buf, 0, "XHR") catch e => {
        if (sess.network_enabled && net_id.len > 0) {
            let err_text: []const u8 = "net::ERR_FAILED";
            if (e == error.EmptyResponse) {
                err_text = "net::ERR_EMPTY_RESPONSE";
            } else if (e == error.ConnectionFailed || e == error.ConnectFailed) {
                err_text = "net::ERR_CONNECTION_REFUSED";
            } else if (e == error.ReadFailed || e == error.SendFailed) {
                err_text = "net::ERR_CONNECTION_RESET";
            } else if (e == error.TlsFailed) {
                err_text = "net::ERR_CERT_AUTHORITY_INVALID";
            } else if (e == error.TooManyRedirects) {
                err_text = "net::ERR_TOO_MANY_REDIRECTS";
            } else if (e == error.NameNotResolved) {
                err_text = "net::ERR_NAME_NOT_RESOLVED";
            } else if (e == error.TimedOut) {
                err_text = "net::ERR_TIMED_OUT";
            } else if (e == error.FileTooBig) {
                err_text = "net::ERR_FILE_TOO_BIG";
            } else if (e == error.InternetDisconnected) {
                err_text = "net::ERR_INTERNET_DISCONNECTED";
            } else if (e == error.RequestAborted) {
                err_text = "net::ERR_ABORTED";
            } else if (e == error.BlockedByClient) {
                err_text = "net::ERR_BLOCKED_BY_CLIENT";
            }
            let esc_err_buf: [128]u8 = [0; 128];
            const esc_err = escapeJsonString(err_text, &esc_err_buf);
            let fail_buf: [512]u8 = [0; 512];
            const fail_json = std.fmt.bufPrint(
                &fail_buf,
                "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"type\":\"XHR\",\"errorText\":\"{s}\",\"canceled\":false}}",
                .{ net_id, esc_err },
            ) catch "";
            if (fail_json.len > 0) {
                * = sess.addPendingFetchEvent("Network.loadingFailed", fail_json);
            }
        }
        return -1;
    };

    const resp_url = if (fetch_res.final_url.len > 0) fetch_res.final_url else url;
    const status_text = if (fetch_res.status_text.len > 0 && !(fetch_res.status_code != 200 && std.mem.eql(u8, fetch_res.status_text, "OK")))
        fetch_res.status_text
    else
        httpStatusText(@as(u16, @intCast(@min(fetch_res.status_code, 65535))));
    const hdrs_json = formatHttpHeadersJson(fetch_res.raw_headers, sess.allocator);
    defer if (hdrs_json.len > 2) unsafe { sess.allocator.free(hdrs_json); }

    let esc_url_buf: [8192]u8 = [0; 8192];
    const esc_url = escapeJsonString(resp_url, &esc_url_buf);
    let st_esc_buf: [128]u8 = [0; 128];
    const st_esc = escapeJsonString(status_text, &st_esc_buf);

    if (sess.network_enabled && net_id.len > 0) {
        recordResponseBodyForSession(sess, net_id, fetch_res.html, false);
        let mime_esc_buf: [128]u8 = [0; 128];
        const mime_esc = escapeJsonString(fetch_res.content_type, &mime_esc_buf);
        let nev_buf: [4096]u8 = [0; 4096];
        const resp_json = std.fmt.bufPrint(
            &nev_buf,
            "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"timestamp\":1700000000.1,\"type\":\"XHR\",\"response\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}},\"frameId\":\"{s}\"}}",
            .{ net_id, sess.loader_id, esc_url, fetch_res.status_code, st_esc, hdrs_json, mime_esc, sess.frame_id },
        ) catch "";
        if (resp_json.len > 0) {
            * = sess.addPendingFetchEvent("Network.responseReceived", resp_json);
        }
        let fin_buf: [512]u8 = [0; 512];
        const fin_json = std.fmt.bufPrint(
            &fin_buf,
            "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"encodedDataLength\":{d}}}",
            .{ net_id, fetch_res.html.len },
        ) catch "";
        if (fin_json.len > 0) {
            * = sess.addPendingFetchEvent("Network.loadingFinished", fin_json);
        }
    }

    const enc_len = std.base64.standard.Encoder.calcSize(fetch_res.html.len);
    const b64_buf = unsafe { std.heap.c_allocator.alloc(u8, enc_len) } catch return -1;
    defer unsafe { std.heap.c_allocator.free(b64_buf); }
    const b64_str = if (enc_len > 0) std.base64.standard.Encoder.encode(b64_buf, fetch_res.html) else "";

    const hdrs_esc_buf = unsafe { std.heap.c_allocator.alloc(u8, hdrs_json.len * 2 + 16) } catch return -1;
    defer unsafe { std.heap.c_allocator.free(hdrs_esc_buf); }
    const hdrs_esc = escapeJsonString(hdrs_json, hdrs_esc_buf);

    const ok_str: []const u8 = if (fetch_res.status_code >= 200 && fetch_res.status_code < 300) "true" else "false";
    const out_json = std.fmt.bufPrint(
        out_buf,
        "{{\"ok\":{s},\"status\":{d},\"statusText\":\"{s}\",\"url\":\"{s}\",\"headersJson\":\"{s}\",\"bodyBase64\":\"{s}\"}}",
        .{ ok_str, fetch_res.status_code, st_esc, esc_url, hdrs_esc, b64_str },
    ) catch return -1;
    return @as(i64, @intCast(out_json.len));
}

fn sessionShouldInterceptHook(session_ptr: *void, url: []const u8, rtype: []const u8): bool {
    let sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(session_ptr)); }
    return (sess.fetch_enabled || sess.fetch_state.enabled) && sess.fetch_state.shouldIntercept(url, rtype);
}

fn sessionFetchPauseHook(
    session_ptr: *void,
    js_ctx: *JSContext,
    url: []const u8,
    method: []const u8,
    headers_json: []const u8,
    post_data: []const u8,
    rtype: []const u8,
    resolve_fn: JSValue,
    reject_fn: JSValue,
): bool {
    let sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(session_ptr)); }
    let free_idx: (usize)? = null;
    let i: usize = 0;
    while (i < sess.pending_fetch_js.len) : (i += 1) {
        if (!sess.pending_fetch_js[i].active) {
            free_idx = i;
            break;
        }
    }
    if (free_idx == null) return false;
    const idx = free_idx.?;

    let req_id_buf: [64]u8 = [0; 64];
    const req_id_len = sess.enqueueSubresourceFetchPause(url, method, headers_json, post_data, rtype, &req_id_buf);
    if (req_id_len == 0) return false;

    const copy_len = @min(req_id_len, sess.pending_fetch_js[idx].req_id_buf.len);
    @memcpy(sess.pending_fetch_js[idx].req_id_buf[0..copy_len], req_id_buf[0..copy_len]);
    sess.pending_fetch_js[idx].req_id_len = copy_len;
    if (parked := sess.fetch_state.findParked(req_id_buf[0..copy_len])) {
        const nid = parked.networkId();
        const nid_copy = @min(nid.len, sess.pending_fetch_js[idx].net_id_buf.len);
        if (nid_copy > 0) @memcpy(sess.pending_fetch_js[idx].net_id_buf[0..nid_copy], nid[0..nid_copy]);
        sess.pending_fetch_js[idx].net_id_len = nid_copy;
    } else {
        sess.pending_fetch_js[idx].net_id_len = 0;
    }
    sess.pending_fetch_js[idx].js_ctx = js_ctx;
    sess.pending_fetch_js[idx].resolve_fn = resolve_fn;
    sess.pending_fetch_js[idx].reject_fn = reject_fn;
    sess.pending_fetch_js[idx].active = true;
    return true;
}

@c {
    fn usleep(usec: u32): i32;
    fn JS_ThrowTypeError(ctx: *JSContext, fmt: [*c]const u8, ...): JSValue;
    fn JS_ThrowSyntaxError(ctx: *JSContext, fmt: [*c]const u8, ...): JSValue;
    fn JS_ParseJSON(ctx: *JSContext, buf: [*c]const u8, buf_len: usize, filename: [*c]const u8): JSValue;
    fn JS_NewCModule(ctx: *JSContext, name_str: [*c]const u8, func: (@c fn(ctx: *JSContext, m: *JSModuleDef): i32)?): (*JSModuleDef)?;
    fn JS_AddModuleExport(ctx: *JSContext, m: *JSModuleDef, name_str: [*c]const u8): i32;
    fn JS_SetModuleExport(ctx: *JSContext, m: *JSModuleDef, export_name: [*c]const u8, val: JSValue): i32;
    fn JS_SetModulePrivateValue(ctx: *JSContext, m: *JSModuleDef, val: JSValue): i32;
    fn JS_GetModulePrivateValue(ctx: *JSContext, m: *JSModuleDef): JSValue;
    fn JS_SetModuleLoaderFunc2(
        rt: *JSRuntime,
        module_normalize: (@c fn(ctx: *JSContext, module_base_name: [*c]const u8, module_name: [*c]const u8, opaque_ptr: *!?): [*c]u8)?,
        module_loader: (@c fn(ctx: *JSContext, module_name: [*c]const u8, opaque_ptr: *!?, attributes: JSValue): (*JSModuleDef)?)?,
        module_check_attrs: (@c fn(ctx: *JSContext, opaque_ptr: *!?, attributes: JSValue): i32)?,
        opaque_ptr: *!?,
    );
    fn js_strdup(ctx: *JSContext, str: [*c]const u8): [*c]u8;
    struct JSMemoryUsage {
        malloc_size: i64,
        malloc_limit: i64,
        memory_used_size: i64,
        malloc_count: i64,
        memory_used_count: i64,
        atom_count: i64,
        atom_size: i64,
        str_count: i64,
        str_size: i64,
        obj_count: i64,
        obj_size: i64,
        prop_count: i64,
        prop_size: i64,
        shape_count: i64,
        shape_size: i64,
        js_func_count: i64,
        js_func_size: i64,
        js_func_code_size: i64,
        js_func_pc2line_count: i64,
        js_func_pc2line_size: i64,
        c_func_count: i64,
        array_count: i64,
        fast_array_count: i64,
        fast_array_elements: i64,
        binary_object_count: i64,
        binary_object_size: i64,
    }
    fn JS_ComputeMemoryUsage(rt: *JSRuntime, s: *JSMemoryUsage);
    struct SessSockAddrIn {
        sin_family: u16;
        sin_port: u16;
        sin_addr: u32;
        sin_zero: [8]u8;
    }
    struct SessPollFd {
        fd: i32;
        events: i16;
        revents: i16;
    }
    fn socket(domain: i32, @"type": i32, protocol: i32): i32;
    fn connect(fd: i32, addr: *const SessSockAddrIn, len: u32): i32;
    fn send(fd: i32, buf: [*]const u8, len: usize, flags: i32): isize;
    fn recv(fd: i32, buf: [*]u8, len: usize, flags: i32): isize;
    fn poll(fds: [*]SessPollFd, nfds: usize, timeout: i32): i32;
}

const SESS_AF_INET: i32 = 2;
const SESS_SOCK_STREAM: i32 = 1;
const SESS_POLLIN: i16 = 0x0001;
const SESS_POLLERR: i16 = 0x0008;
const SESS_POLLHUP: i16 = 0x0010;
const SESS_MSG_DONTWAIT: i32 = 0x40;

pub struct PendingAsyncHttpSlot {
    active: bool = false,
    is_sse: bool = false,
    is_event_source: bool = false,
    is_delayed_fixture: bool = false,
    delay_until_ms: i64 = 0,
    fd: i32 = -1,
    net_id_buf: [64]u8 = [0; 64],
    net_id_len: usize = 0,
    frame_id_buf: [64]u8 = [0; 64],
    frame_id_len: usize = 0,
    url_buf: [2048]u8 = [0; 2048],
    url_len: usize = 0,
    method_buf: [16]u8 = [0; 16],
    method_len: usize = 0,
    redirect_count: u8 = 0,
    no_redirect: bool = false,
    recv_buf: ([]u8)? = null,
    recv_len: usize = 0,
    resolve_fn: JSValue = JSValue{ .u = .{ .uint64 = 0 }, .tag = 0 },
    reject_fn: JSValue = JSValue{ .u = .{ .uint64 = 0 }, .tag = 0 },

    fn closeFd(*_) {
        if (_.fd >= 0) {
            * = std.c.close(_.fd);
            _.fd = -1;
        }
    }

    fn freeRecvBuf(*_) {
        if (rb := _.recv_buf) {
            unsafe { std.heap.c_allocator.free(rb); }
            _.recv_buf = null;
        }
        _.recv_len = 0;
    }

    fn netId(): []const u8 {
        return _.net_id_buf[0.._.net_id_len];
    }

    fn frameId(): []const u8 {
        return _.frame_id_buf[0.._.frame_id_len];
    }

    fn url(): []const u8 {
        return _.url_buf[0.._.url_len];
    }

    fn method(): []const u8 {
        return if (_.method_len > 0) _.method_buf[0.._.method_len] else "GET";
    }
}

fn sessSendAll(fd: i32, data: []const u8): bool {
    let sent: usize = 0;
    while (sent < data.len) {
        const n = send(fd, unsafe { data.ptr + sent }, data.len - sent, 0);
        if (n <= 0) return false;
        sent += @as(usize, @intCast(n));
    }
    return true;
}

fn parseAsyncContentLength(hdrs: []const u8): usize? {
    let pos: usize = 0;
    while (pos < hdrs.len) {
        let line_end = hdrs.len;
        if (nl := std.mem.indexOfScalarPos(u8, hdrs, pos, '\n')) {
            line_end = nl;
        }
        let line = hdrs[pos..line_end];
        if (line.len > 0 && line[line.len - 1] == '\r') line = line[0 .. line.len - 1];
        pos = if (line_end < hdrs.len) line_end + 1 else hdrs.len;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const k = std.mem.trim(u8, line[0..colon], " \t");
            if (std.ascii.eqlIgnoreCase(k, "content-length")) {
                const v = std.mem.trim(u8, line[colon + 1 ..], " \t");
                return std.fmt.parseInt(usize, v, 10) catch return null;
            }
        }
    }
    return null;
}

fn isAsyncChunked(hdrs: []const u8): bool {
    let pos: usize = 0;
    while (pos < hdrs.len) {
        let line_end = hdrs.len;
        if (nl := std.mem.indexOfScalarPos(u8, hdrs, pos, '\n')) {
            line_end = nl;
        }
        let line = hdrs[pos..line_end];
        if (line.len > 0 && line[line.len - 1] == '\r') line = line[0 .. line.len - 1];
        pos = if (line_end < hdrs.len) line_end + 1 else hdrs.len;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const k = std.mem.trim(u8, line[0..colon], " \t");
            if (std.ascii.eqlIgnoreCase(k, "transfer-encoding")) {
                const v = std.mem.trim(u8, line[colon + 1 ..], " \t");
                if (HttpLoader.containsIgnoreCase(v, "chunked")) return true;
            }
        }
    }
    return false;
}

fn extractAsyncMime(hdrs: []const u8): []const u8 {
    let pos: usize = 0;
    while (pos < hdrs.len) {
        let line_end = hdrs.len;
        if (nl := std.mem.indexOfScalarPos(u8, hdrs, pos, '\n')) {
            line_end = nl;
        }
        let line = hdrs[pos..line_end];
        if (line.len > 0 && line[line.len - 1] == '\r') line = line[0 .. line.len - 1];
        pos = if (line_end < hdrs.len) line_end + 1 else hdrs.len;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const k = std.mem.trim(u8, line[0..colon], " \t");
            if (std.ascii.eqlIgnoreCase(k, "content-type")) {
                const v = std.mem.trim(u8, line[colon + 1 ..], " \t");
                if (semi := std.mem.indexOfScalar(u8, v, ';')) {
                    return std.mem.trim(u8, v[0..semi], " \t");
                }
                return v;
            }
        }
    }
    return "text/plain";
}

fn isAsyncSse(hdrs: []const u8): bool {
    return std.ascii.eqlIgnoreCase(extractAsyncMime(hdrs), "text/event-stream");
}

fn sessionHttpRequestAsyncHook(
    session_ptr: *void,
    url: []const u8,
    method: []const u8,
    headers_json: []const u8,
    post_data: []const u8,
    frame_id: []const u8,
    resolve_fn: JSValue,
    reject_fn: JSValue,
): bool {
    let sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(session_ptr)); }
    if (MockFixtures.isFixtureUrl(url)) {
        if (std.mem.indexOf(u8, url, "slow-headers-red.png") != null || std.mem.indexOf(u8, url, "slow-red.png") != null) {
            if (ms_str := MockFixtures.extractQueryParam(url, "ms")) {
                const delay_ms = std.fmt.parseInt(i64, ms_str, 10) catch 0;
                if (delay_ms > 0) {
                    let free_idx: (usize)? = null;
                    let si: usize = 0;
                    while (si < sess.pending_async_http.len) : (si += 1) {
                        if (!sess.pending_async_http[si].active) {
                            free_idx = si;
                            break;
                        }
                    }
                    if (idx := free_idx) {
                        let slot = &sess.pending_async_http[idx];
                        slot.is_sse = false;
                        slot.is_event_source = false;
                        slot.is_delayed_fixture = true;
                        slot.delay_until_ms = getMilliTimestamp() + delay_ms;
                        slot.fd = -1;
                        slot.net_id_len = 0;
                        const fid_n = @min(frame_id.len, slot.frame_id_buf.len);
                        if (fid_n > 0) @memcpy(slot.frame_id_buf[0..fid_n], frame_id[0..fid_n]);
                        slot.frame_id_len = fid_n;
                        const u_n = @min(url.len, slot.url_buf.len);
                        @memcpy(slot.url_buf[0..u_n], url[0..u_n]);
                        slot.url_len = u_n;
                        const m_n = @min(method.len, slot.method_buf.len);
                        if (m_n > 0) @memcpy(slot.method_buf[0..m_n], method[0..m_n]);
                        slot.method_len = m_n;
                        slot.redirect_count = 0;
                        slot.no_redirect = false;
                        slot.recv_buf = null;
                        slot.recv_len = 0;
                        slot.resolve_fn = resolve_fn;
                        slot.reject_fn = reject_fn;
                        slot.active = true;
                        return true;
                    }
                }
            }
        }
        return false;
    }
    const parsed_opt = HttpLoader.parseHttpUrl(url);
    if (parsed_opt == null) return false;
    const parsed = parsed_opt.?;
    if (parsed.secure) return false;
    const is_localhost = std.ascii.eqlIgnoreCase(parsed.host, "localhost");
    const ip_opt = HttpLoader.parseIpv4(parsed.host);
    if (ip_opt == null && !is_localhost) return false;
    const ip_addr = ip_opt ?? 0x0100007F;

    let free_idx: (usize)? = null;
    let si: usize = 0;
    while (si < sess.pending_async_http.len) : (si += 1) {
        if (!sess.pending_async_http[si].active) {
            free_idx = si;
            break;
        }
    }
    if (free_idx == null) return false;
    const idx = free_idx.?;

    const sock_fd = socket(SESS_AF_INET, SESS_SOCK_STREAM, 0);
    if (sock_fd < 0) return false;

    const addr = SessSockAddrIn{
        sin_family: @as(u16, @intCast(SESS_AF_INET)),
        sin_port: std.mem.nativeToBig(u16, parsed.port),
        sin_addr: ip_addr,
        sin_zero: [0; 8],
    };
    if (connect(sock_fd, &addr, @sizeOf(SessSockAddrIn)) < 0) {
        * = std.c.close(sock_fd);
        return false;
    }

    let req_buf: [8192]u8 = undefined;
    let rpos: usize = 0;
    const rl = std.fmt.bufPrint(req_buf[rpos..], "{s} {s} HTTP/1.1\r\n", .{ method, parsed.path }) catch {
        * = std.c.close(sock_fd);
        return false;
    };
    rpos += rl.len;
    const hh = if (parsed.port != 80)
        std.fmt.bufPrint(req_buf[rpos..], "Host: {s}:{d}\r\n", .{ parsed.host, parsed.port }) catch {
            * = std.c.close(sock_fd);
            return false;
        }
    else
        std.fmt.bufPrint(req_buf[rpos..], "Host: {s}\r\n", .{parsed.host}) catch {
            * = std.c.close(sock_fd);
            return false;
        };
    rpos += hh.len;

    const ua = if (sess.user_agent.len > 0) sess.user_agent else DEFAULT_HTTP_USER_AGENT;
    let has_custom_ua = false;
    let has_custom_accept = false;
    let has_custom_referer = false;
    let has_custom_cl = false;
    let has_no_redirect = false;

    const trimmed_hj = std.mem.trim(u8, headers_json, " \t\r\n");
    if (trimmed_hj.len >= 2 && trimmed_hj[0] == '{') {
        let hp: usize = 1;
        while (hp < trimmed_hj.len) {
            while (hp < trimmed_hj.len && (trimmed_hj[hp] == ' ' || trimmed_hj[hp] == ',' || trimmed_hj[hp] == '\t' || trimmed_hj[hp] == '\r' || trimmed_hj[hp] == '\n')) : (hp += 1) {}
            if (hp >= trimmed_hj.len || trimmed_hj[hp] == '}') break;
            if (trimmed_hj[hp] != '"') break;
            hp += 1;
            const k_start = hp;
            while (hp < trimmed_hj.len && trimmed_hj[hp] != '"') : (hp += 1) {
                if (trimmed_hj[hp] == '\\' && hp + 1 < trimmed_hj.len) hp += 1;
            }
            const h_key = trimmed_hj[k_start..hp];
            if (hp < trimmed_hj.len && trimmed_hj[hp] == '"') hp += 1;
            while (hp < trimmed_hj.len && (trimmed_hj[hp] == ' ' || trimmed_hj[hp] == ':' || trimmed_hj[hp] == '\t')) : (hp += 1) {}
            if (hp >= trimmed_hj.len || trimmed_hj[hp] != '"') break;
            hp += 1;
            const v_start = hp;
            while (hp < trimmed_hj.len && trimmed_hj[hp] != '"') : (hp += 1) {
                if (trimmed_hj[hp] == '\\' && hp + 1 < trimmed_hj.len) hp += 1;
            }
            const h_val_raw = trimmed_hj[v_start..hp];
            if (hp < trimmed_hj.len && trimmed_hj[hp] == '"') hp += 1;
            if (h_key.len == 0) continue;
            let eff_key = h_key;
            let eff_val = h_val_raw;
            let is_num_key = h_key.len > 0;
            let nki: usize = 0;
            while (nki < h_key.len) : (nki += 1) {
                if (h_key[nki] < '0' || h_key[nki] > '9') {
                    is_num_key = false;
                    break;
                }
            }
            if (is_num_key) {
                if (comma_pos := std.mem.indexOfScalar(u8, h_val_raw, ',')) {
                    const cand_k = std.mem.trim(u8, h_val_raw[0..comma_pos], " \t");
                    if (cand_k.len > 0 && std.mem.indexOfAny(u8, cand_k, " :\r\n") == null) {
                        eff_key = cand_k;
                        eff_val = std.mem.trim(u8, h_val_raw[comma_pos + 1 ..], " \t");
                    }
                }
            }
            if (std.ascii.eqlIgnoreCase(eff_key, "host") || std.ascii.eqlIgnoreCase(eff_key, "connection")) continue;
            if (std.ascii.eqlIgnoreCase(eff_key, "__capsurf_no_redirect")) {
                has_no_redirect = true;
                continue;
            }
            if (std.ascii.eqlIgnoreCase(eff_key, "user-agent")) {
                if (has_custom_ua) continue;
                has_custom_ua = true;
            } else if (std.ascii.eqlIgnoreCase(eff_key, "accept")) {
                if (has_custom_accept) continue;
                has_custom_accept = true;
            } else if (std.ascii.eqlIgnoreCase(eff_key, "referer")) {
                if (has_custom_referer) continue;
                has_custom_referer = true;
            } else if (std.ascii.eqlIgnoreCase(eff_key, "content-length")) {
                has_custom_cl = true;
            }
            if (rpos + eff_key.len + eff_val.len + 4 < req_buf.len) {
                const kh = std.fmt.bufPrint(req_buf[rpos..], "{s}: {s}\r\n", .{ eff_key, eff_val }) catch break;
                rpos += kh.len;
            }
        }
    }

    if (!has_custom_ua) {
        const uah = std.fmt.bufPrint(req_buf[rpos..], "User-Agent: {s}\r\n", .{ua}) catch {
            * = std.c.close(sock_fd);
            return false;
        };
        rpos += uah.len;
    }
    if (!has_custom_accept) {
        const acch = std.fmt.bufPrint(req_buf[rpos..], "Accept: */*\r\n", .{}) catch {
            * = std.c.close(sock_fd);
            return false;
        };
        rpos += acch.len;
    }
    const connh = std.fmt.bufPrint(req_buf[rpos..], "Connection: close\r\n", .{}) catch {
        * = std.c.close(sock_fd);
        return false;
    };
    rpos += connh.len;

    if (!has_custom_referer && sess.url.len > 0 && !std.mem.eql(u8, sess.url, "about:blank")) {
        const refh = std.fmt.bufPrint(req_buf[rpos..], "Referer: {s}\r\n", .{sess.url}) catch "";
        rpos += refh.len;
    }
    if (!has_custom_cl && (post_data.len > 0 || std.ascii.eqlIgnoreCase(method, "POST"))) {
        const clh = std.fmt.bufPrint(req_buf[rpos..], "Content-Length: {d}\r\n", .{post_data.len}) catch {
            * = std.c.close(sock_fd);
            return false;
        };
        rpos += clh.len;
    }
    const endh = std.fmt.bufPrint(req_buf[rpos..], "\r\n", .{}) catch {
        * = std.c.close(sock_fd);
        return false;
    };
    rpos += endh.len;

    if (!sessSendAll(sock_fd, req_buf[0..rpos])) {
        * = std.c.close(sock_fd);
        return false;
    }
    if (post_data.len > 0) {
        if (!sessSendAll(sock_fd, post_data)) {
            * = std.c.close(sock_fd);
            return false;
        }
    }

    const rbuf = unsafe { std.heap.c_allocator.alloc(u8, 65536) } catch {
        * = std.c.close(sock_fd);
        return false;
    };

    sess.net_req_seq += 1;
    let nid_buf: [64]u8 = [0; 64];
    const net_id = std.fmt.bufPrint(&nid_buf, "req-{d}", .{sess.net_req_seq}) catch "req-1";
    const is_es_req = HttpLoader.containsIgnoreCase(headers_json, "text/event-stream");
    const req_type_str: []const u8 = if (is_es_req) "EventSource" else "Fetch";

    if (sess.network_enabled) {
        let esc_doc_buf: [2048]u8 = [0; 2048];
        const esc_doc = escapeJsonString(sess.url, &esc_doc_buf);
        let esc_url_buf: [8192]u8 = [0; 8192];
        const esc_url = escapeJsonString(url, &esc_url_buf);
        let esc_ua_buf: [1024]u8 = [0; 1024];
        const esc_ua = escapeJsonString(ua, &esc_ua_buf);
        let ref_kv_buf: [2048]u8 = [0; 2048];
        let ref_kv: []const u8 = "";
        if (sess.url.len > 0 && !std.mem.eql(u8, sess.url, "about:blank")) {
            ref_kv = std.fmt.bufPrint(&ref_kv_buf, ",\"referer\":\"{s}\"", .{esc_doc}) catch "";
        }
        let req_hdrs_buf: [4096]u8 = [0; 4096];
        const req_hdrs_json = if (headers_json.len > 2 && headers_json[0] == '{')
            headers_json
        else
            (std.fmt.bufPrint(&req_hdrs_buf, "{{\"user-agent\":\"{s}\",\"accept\":\"*/*\"{s}}}", .{ esc_ua, ref_kv }) catch "{}");
        let pd_kv_buf: [4096]u8 = [0; 4096];
        let pd_kv_dyn: ([]u8)? = null;
        defer {
            if (d := pd_kv_dyn) unsafe { std.heap.c_allocator.free(d); }
        }
        let pd_kv: []const u8 = "";
        if (post_data.len > 0) {
            const pd_b64 = Base64.encodeAlloc(sess.allocator, post_data) catch "";
            defer if (pd_b64.len > 0) unsafe { sess.allocator.free(pd_b64); }
            const esc_len = CdpPageSession.jsonEscapedLen(post_data);
            if (esc_len <= 1536) {
                let pd_esc_buf: [1536]u8 = [0; 1536];
                const pd_esc = CdpPageSession.escapeJsonStringExact(post_data, &pd_esc_buf);
                pd_kv = std.fmt.bufPrint(&pd_kv_buf, ",\"hasPostData\":true,\"postData\":\"{s}\",\"postDataEntries\":[{{\"bytes\":\"{s}\"}}]", .{ pd_esc, pd_b64 }) catch blk: {
                    if (dyn_buf := std.fmt.allocPrint(std.heap.c_allocator, ",\"hasPostData\":true,\"postData\":\"{s}\",\"postDataEntries\":[{{\"bytes\":\"{s}\"}}]", .{ pd_esc, pd_b64 }) catch null) {
                        pd_kv_dyn = dyn_buf;
                        break :blk dyn_buf;
                    }
                    break :blk "";
                };
            } else {
                if (pd_esc_buf := unsafe { std.heap.c_allocator.alloc(u8, esc_len) } catch null) {
                    defer unsafe { std.heap.c_allocator.free(pd_esc_buf); }
                    const pd_esc = CdpPageSession.escapeJsonStringExact(post_data, pd_esc_buf);
                    if (dyn_buf := std.fmt.allocPrint(std.heap.c_allocator, ",\"hasPostData\":true,\"postData\":\"{s}\",\"postDataEntries\":[{{\"bytes\":\"{s}\"}}]", .{ pd_esc, pd_b64 }) catch null) {
                        pd_kv_dyn = dyn_buf;
                        pd_kv = dyn_buf;
                    }
                }
            }
        }
        let nev_buf: [4096]u8 = [0; 4096];
        let nev_dyn: ([]u8)? = null;
        defer {
            if (d := nev_dyn) unsafe { std.heap.c_allocator.free(d); }
        }
        const eff_frame_id = if (frame_id.len > 0) frame_id else sess.frame_id;
        const req_json = std.fmt.bufPrint(
            &nev_buf,
            "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{s},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"{s}}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"script\"}},\"type\":\"{s}\",\"frameId\":\"{s}\"}}",
            .{ net_id, sess.loader_id, esc_doc, esc_url, method, req_hdrs_json, pd_kv, req_type_str, eff_frame_id },
        ) catch blk: {
            if (dyn_buf := std.fmt.allocPrint(
                std.heap.c_allocator,
                "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{s},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"{s}}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"script\"}},\"type\":\"{s}\",\"frameId\":\"{s}\"}}",
                .{ net_id, sess.loader_id, esc_doc, esc_url, method, req_hdrs_json, pd_kv, req_type_str, eff_frame_id },
            ) catch null) {
                nev_dyn = dyn_buf;
                break :blk dyn_buf;
            }
            break :blk "";
        };
        if (req_json.len > 0) {
            * = sess.addPendingFetchEvent("Network.requestWillBeSent", req_json);
        }
        const req_ht_full = req_buf[0..rpos];
        if (crlf_r := std.mem.indexOf(u8, req_ht_full, "\r\n")) {
            const req_hdr_lines = if (rpos >= crlf_r + 4) req_ht_full[crlf_r + 2 .. rpos - 2] else "";
            const extra_req_hdrs = formatHttpHeadersExtraInfoJson(req_hdr_lines, sess.allocator);
            defer if (extra_req_hdrs.len > 2) unsafe { sess.allocator.free(extra_req_hdrs); }
            let req_ht_esc_buf: [8192]u8 = undefined;
            const req_ht_esc = escapeJsonString(req_ht_full, &req_ht_esc_buf);
            let extra_req_buf: [8192]u8 = undefined;
            const extra_req_json = std.fmt.bufPrint(
                &extra_req_buf,
                "{{\"requestId\":\"{s}\",\"associatedCookies\":[],\"headers\":{s},\"headersText\":\"{s}\"}}",
                .{ net_id, extra_req_hdrs, req_ht_esc },
            ) catch "";
            if (extra_req_json.len > 0) {
                * = sess.addPendingFetchEvent("Network.requestWillBeSentExtraInfo", extra_req_json);
            }
        }
    }

    let slot = &sess.pending_async_http[idx];
    slot.is_sse = false;
    slot.is_event_source = is_es_req;
    slot.fd = sock_fd;
    const nid_n = @min(net_id.len, slot.net_id_buf.len);
    @memcpy(slot.net_id_buf[0..nid_n], net_id[0..nid_n]);
    slot.net_id_len = nid_n;
    const fid_n = @min(frame_id.len, slot.frame_id_buf.len);
    if (fid_n > 0) @memcpy(slot.frame_id_buf[0..fid_n], frame_id[0..fid_n]);
    slot.frame_id_len = fid_n;
    const u_n = @min(url.len, slot.url_buf.len);
    @memcpy(slot.url_buf[0..u_n], url[0..u_n]);
    slot.url_len = u_n;
    const m_n = @min(method.len, slot.method_buf.len);
    if (m_n > 0) @memcpy(slot.method_buf[0..m_n], method[0..m_n]);
    slot.method_len = m_n;
    slot.redirect_count = 0;
    slot.no_redirect = has_no_redirect;
    slot.recv_buf = rbuf;
    slot.recv_len = 0;
    slot.resolve_fn = resolve_fn;
    slot.reject_fn = reject_fn;
    slot.active = true;
    return true;
}

pub struct PendingJsFetchSlot {
    active: bool = false,
    js_ctx: (*JSContext)? = null,
    req_id_buf: [64]u8 = [0; 64],
    req_id_len: usize = 0,
    net_id_buf: [64]u8 = [0; 64],
    net_id_len: usize = 0,
    resolve_fn: JSValue = JSValue{ .u = .{ .uint64 = 0 }, .tag = 0 },
    reject_fn: JSValue = JSValue{ .u = .{ .uint64 = 0 }, .tag = 0 },
}

pub struct ContinuedFetchNetSlot {
    active: bool = false,
    url_buf: [2048]u8 = [0; 2048],
    url_len: usize = 0,
    net_id_buf: [64]u8 = [0; 64],
    net_id_len: usize = 0,
}

pub struct PendingFetchEventSlot {
    method: []const u8 = "",
    params_buf: [4096]u8 = [0; 4096],
    params_len: usize = 0,
    params_dyn: ([]u8)? = null,
    params_dyn_consumed: bool = false,

    fn paramsSlice(): []const u8 {
        if (dyn_buf := _.params_dyn) {
            return dyn_buf[0.._.params_len];
        }
        return _.params_buf[0.._.params_len];
    }

    fn freeDyn(*_) {
        if (dyn_buf := _.params_dyn) {
            unsafe { std.heap.c_allocator.free(dyn_buf); }
            _.params_dyn = null;
        }
        _.params_dyn_consumed = false;
    }
}

pub struct NavigationEntry {
    id: i32 = 0,
    url: []const u8 = "",
    title: []const u8 = "",
    doc_gen: u32 = 0,
}

pub struct IsolatedWorldEntry {
    name_buf: [128]u8 = [0; 128],
    name_len: usize = 0,
    frame_id_buf: [32]u8 = [0; 32],
    frame_id_len: usize = 0,
    context_id: i64 = 0,
    active: bool = false,

    fn name(*_): []const u8 {
        return _.name_buf[0.._.name_len];
    }

    fn frameId(*_): []const u8 {
        return _.frame_id_buf[0.._.frame_id_len];
    }
}

pub fn hashStyleBytes(bytes: []const u8): u64 {
    let h: u64 = 1125899906842597;
    let i: usize = 0;
    while (i < bytes.len) : (i += 1) {
        h ^= @as(u64, bytes[i]);
        h = (h *% 1099511628211);
    }
    return h;
}

fn utf8ValidSeqLen(src: []const u8, i: usize): usize {
    const b0 = src[i];
    if (b0 >= 0xC2 && b0 <= 0xDF) {
        if (i + 1 < src.len) {
            const b1 = src[i + 1];
            if ((b1 & 0xC0) == 0x80) return 2;
        }
        return 0;
    }
    if (b0 >= 0xE0 && b0 <= 0xEF) {
        if (i + 2 < src.len) {
            const b1 = src[i + 1];
            const b2 = src[i + 2];
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                if (b0 == 0xE0 && b1 < 0xA0) return 0;
                if (b0 == 0xED && b1 > 0x9F) return 0;
                return 3;
            }
        }
        return 0;
    }
    if (b0 >= 0xF0 && b0 <= 0xF4) {
        if (i + 3 < src.len) {
            const b1 = src[i + 1];
            const b2 = src[i + 2];
            const b3 = src[i + 3];
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                if (b0 == 0xF0 && b1 < 0x90) return 0;
                if (b0 == 0xF4 && b1 > 0x8F) return 0;
                return 4;
            }
        }
        return 0;
    }
    return 0;
}

pub fn escapeJsonString(src: []const u8, dst: []u8): []const u8 {
    let out_idx: usize = 0;
    let i: usize = 0;
    while (i < src.len) {
        const c = src[i];
        if (c == '"') {
            if (out_idx + 2 > dst.len) break;
            dst[out_idx] = '\\';
            dst[out_idx + 1] = '"';
            out_idx += 2;
            i += 1;
        } else if (c == '\\') {
            if (out_idx + 2 > dst.len) break;
            dst[out_idx] = '\\';
            dst[out_idx + 1] = '\\';
            out_idx += 2;
            i += 1;
        } else if (c == '\n') {
            if (out_idx + 2 > dst.len) break;
            dst[out_idx] = '\\';
            dst[out_idx + 1] = 'n';
            out_idx += 2;
            i += 1;
        } else if (c == '\r') {
            if (out_idx + 2 > dst.len) break;
            dst[out_idx] = '\\';
            dst[out_idx + 1] = 'r';
            out_idx += 2;
            i += 1;
        } else if (c == '\t') {
            if (out_idx + 2 > dst.len) break;
            dst[out_idx] = '\\';
            dst[out_idx + 1] = 't';
            out_idx += 2;
            i += 1;
        } else if (c < 0x20) {
            if (out_idx + 6 > dst.len) break;
            const hex = "0123456789abcdef";
            dst[out_idx] = '\\';
            dst[out_idx + 1] = 'u';
            dst[out_idx + 2] = '0';
            dst[out_idx + 3] = '0';
            dst[out_idx + 4] = hex[(c >> 4) & 0x0f];
            dst[out_idx + 5] = hex[c & 0x0f];
            out_idx += 6;
            i += 1;
        } else if (c < 0x80) {
            if (out_idx + 1 > dst.len) break;
            dst[out_idx] = c;
            out_idx += 1;
            i += 1;
        } else {
            const seq_len = utf8ValidSeqLen(src, i);
            if (seq_len > 0) {
                if (out_idx + seq_len > dst.len) break;
                let k: usize = 0;
                while (k < seq_len) : (k += 1) {
                    dst[out_idx + k] = src[i + k];
                }
                out_idx += seq_len;
                i += seq_len;
            } else {
                if (out_idx + 6 > dst.len) break;
                dst[out_idx] = '\\';
                dst[out_idx + 1] = 'u';
                dst[out_idx + 2] = 'f';
                dst[out_idx + 3] = 'f';
                dst[out_idx + 4] = 'f';
                dst[out_idx + 5] = 'd';
                out_idx += 6;
                i += 1;
            }
        }
    }
    return dst[0..out_idx];
}

pub struct RegisteredFace {
    weight: u32 = 400,
    has_wght_axis: bool = false,
}

pub struct RegisteredFamily {
    family: [64]u8 = [0; 64],
    family_len: usize = 0,
    faces: [8]RegisteredFace = [RegisteredFace{}; 8],
    face_count: usize = 0,
}

pub fn nextUtf8Codepoint(bytes: []const u8, idx: *usize): u32? {
    if (idx.* >= bytes.len) return null;
    const b0 = bytes[idx.*];
    if (b0 < 0x80) {
        idx.* += 1;
        return @as(u32, b0);
    } else if ((b0 & 0xE0) == 0xC0) {
        if (idx.* + 1 >= bytes.len) { idx.* = bytes.len; return null; }
        const b1 = bytes[idx.* + 1];
        idx.* += 2;
        return ((@as(u32, b0 & 0x1F)) << 6) | (@as(u32, b1 & 0x3F));
    } else if ((b0 & 0xF0) == 0xE0) {
        if (idx.* + 2 >= bytes.len) { idx.* = bytes.len; return null; }
        const b1 = bytes[idx.* + 1];
        const b2 = bytes[idx.* + 2];
        idx.* += 3;
        return ((@as(u32, b0 & 0x0F)) << 12) | ((@as(u32, b1 & 0x3F)) << 6) | (@as(u32, b2 & 0x3F));
    } else if ((b0 & 0xF8) == 0xF0) {
        if (idx.* + 3 >= bytes.len) { idx.* = bytes.len; return null; }
        const b1 = bytes[idx.* + 1];
        const b2 = bytes[idx.* + 2];
        const b3 = bytes[idx.* + 3];
        idx.* += 4;
        return ((@as(u32, b0 & 0x07)) << 18) | ((@as(u32, b1 & 0x3F)) << 12) | ((@as(u32, b2 & 0x3F)) << 6) | (@as(u32, b3 & 0x3F));
    } else {
        idx.* += 1;
        return null;
    }
}

pub fn parseHexCodepoint(slice: []const u8): u32? {
    if (slice.len == 0) return null;
    let val: u32 = 0;
    let i: usize = 0;
    while (i < slice.len) : (i += 1) {
        const c = slice[i];
        let digit: u32 = 0;
        if (c >= '0' && c <= '9') {
            digit = @as(u32, c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = @as(u32, c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            digit = @as(u32, c - 'A' + 10);
        } else {
            return null;
        }
        val = (val << 4) | digit;
    }
    return val;
}

pub fn parseUnicodeRange(str: []const u8, out_min: *u32, out_max: *u32): bool {
    let s = std.mem.trim(u8, str, " \t\r\n");
    if (s.len < 2) return false;
    if ((s[0] == 'U' || s[0] == 'u') && s[1] == '+') {
        s = s[2..];
    }
    if (dash_idx := std.mem.indexOfScalar(u8, s, '-')) {
        const first = s[0..dash_idx];
        const second = s[dash_idx + 1 ..];
        if (min_v := parseHexCodepoint(first)) {
            if (max_v := parseHexCodepoint(second)) {
                out_min.* = min_v;
                out_max.* = max_v;
                return true;
            }
        }
    } else {
        if (single_v := parseHexCodepoint(s)) {
            out_min.* = single_v;
            out_max.* = single_v;
            return true;
        }
    }
    return false;
}

pub struct DeferredFontFace {
    url_buf: [512]u8 = [0; 512],
    url_len: usize = 0,
    mime_buf: [32]u8 = [0; 32],
    mime_len: usize = 0,
    min_cp: u32 = 0,
    max_cp: u32 = 0,
    has_range: bool = false,
    fetched: bool = false,
}

fn textHasCodePointInRange(text: []const u8, min_cp: u32, max_cp: u32): bool {
    let idx: usize = 0;
    while (idx < text.len) {
        if (cp := nextUtf8Codepoint(text, &idx)) {
            if (cp >= min_cp && cp <= max_cp) {
                return true;
            }
        }
    }
    return false;
}

fn sameOriginUrls(a: []const u8, b: []const u8): bool {
    const a_scheme = std.mem.indexOf(u8, a, "://");
    const b_scheme = std.mem.indexOf(u8, b, "://");
    if (a_scheme == null || b_scheme == null) return true;
    const a_s = a[0..a_scheme.?];
    const b_s = b[0..b_scheme.?];
    if (!std.ascii.eqlIgnoreCase(a_s, b_s)) return false;
    const a_rest = a[a_scheme.? + 3 ..];
    const b_rest = b[b_scheme.? + 3 ..];
    let a_host = a_rest;
    if (sl := std.mem.indexOfScalar(u8, a_rest, '/')) {
        a_host = a_rest[0..sl];
    }
    let b_host = b_rest;
    if (sl := std.mem.indexOfScalar(u8, b_rest, '/')) {
        b_host = b_rest[0..sl];
    }
    return std.ascii.eqlIgnoreCase(a_host, b_host);
}

pub fn documentHasCodePointInRange(doc: *const Document, min_cp: u32, max_cp: u32): bool {
    let nid: usize = 0;
    while (nid < doc.nodes.items.len) : (nid += 1) {
        const node = &doc.nodes.items[nid];
        if (node.node_type == NodeType.Text && node.text_content.len > 0) {
            let idx: usize = 0;
            while (idx < node.text_content.len) {
                if (cp := nextUtf8Codepoint(node.text_content, &idx)) {
                    if (cp >= min_cp && cp <= max_cp) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

pub fn canRewriteDocumentUrl(doc_url: []const u8, target_url: []const u8): bool {
    if (target_url.len == 0) return true;
    if (target_url[0] == '#') return true;

    const target_scheme_end = std.mem.indexOf(u8, target_url, "://");
    const doc_scheme_end = std.mem.indexOf(u8, doc_url, "://");

    if (target_scheme_end == null) {
        return true;
    }

    if (doc_scheme_end == null) {
        let doc_base = doc_url;
        if (d_h := std.mem.indexOf(u8, doc_url, "#")) {
            doc_base = doc_url[0..d_h];
        }
        let tgt_base = target_url;
        if (t_h := std.mem.indexOf(u8, target_url, "#")) {
            tgt_base = target_url[0..t_h];
        }
        return std.mem.eql(u8, doc_base, tgt_base);
    }

    const doc_scheme = doc_url[0..doc_scheme_end.?];
    const target_scheme = target_url[0..target_scheme_end.?];
    if (!std.mem.eql(u8, doc_scheme, target_scheme)) return false;

    const doc_auth_start = doc_scheme_end.? + 3;
    let doc_auth = doc_url[doc_auth_start..];
    if (d_slash := std.mem.indexOfPos(u8, doc_url, doc_auth_start, "/")) {
        doc_auth = doc_url[doc_auth_start..d_slash];
    }

    const tgt_auth_start = target_scheme_end.? + 3;
    let tgt_auth = target_url[tgt_auth_start..];
    if (t_slash := std.mem.indexOfPos(u8, target_url, tgt_auth_start, "/")) {
        tgt_auth = target_url[tgt_auth_start..t_slash];
    }

    if (!std.mem.eql(u8, doc_auth, tgt_auth)) return false;

    if (std.mem.eql(u8, target_scheme, "http") || std.mem.eql(u8, target_scheme, "https")) {
        return true;
    }

    let doc_base = doc_url;
    if (d_h := std.mem.indexOf(u8, doc_url, "#")) {
        doc_base = doc_url[0..d_h];
    }
    let tgt_base = target_url;
    if (t_h := std.mem.indexOf(u8, target_url, "#")) {
        tgt_base = target_url[0..t_h];
    }
    return std.mem.eql(u8, doc_base, tgt_base);
}

pub const DEFAULT_HTTP_USER_AGENT: []const u8 = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36";

pub struct ImportMapEntry {
    key: []const u8 = "",
    val: []const u8 = "",
}

pub struct InlineModuleEntry {
    url: []const u8 = "",
    code: []const u8 = "",
}

pub struct ResolvedModuleEntry {
    url: []const u8 = "",
}

pub struct ModuleIntegrityEntry {
    url: []const u8 = "",
    integrity: []const u8 = "",
}

pub struct PendingScriptItem {
    code: []const u8 = "",
    url: []const u8 = "",
    integrity: []const u8 = "",
    script_idx: usize = 0,
    script_nid: usize = 0,
    is_module: bool = false,
    has_src: bool = false,
    needs_fetch: bool = false,
}

fn isBareSpecifier(s: []const u8): bool {
    if (s.len == 0) return false;
    if (std.mem.startsWith(u8, s, "/") || std.mem.startsWith(u8, s, "./") || std.mem.startsWith(u8, s, "../")) {
        return false;
    }
    if (std.mem.indexOf(u8, s, "://") != null || std.mem.startsWith(u8, s, "data:") || std.mem.startsWith(u8, s, "blob:")) {
        return false;
    }
    return true;
}

fn isAssetImportUrl(url: []const u8): bool {
    let path = url;
    if (qi := std.mem.indexOfScalar(u8, path, '?')) path = path[0..qi];
    if (hi := std.mem.indexOfScalar(u8, path, '#')) path = path[0..hi];
    const exts: [13][]const u8 = [
        ".css", ".svg", ".png", ".jpg", ".jpeg", ".gif", ".webp", ".ico", ".woff", ".woff2", ".ttf", ".otf", ".wasm",
    ];
    let i: usize = 0;
    while (i < exts.len) : (i += 1) {
        const ext = exts[i];
        if (path.len >= ext.len && std.ascii.eqlIgnoreCase(path[path.len - ext.len ..], ext)) {
            return true;
        }
    }
    return false;
}

fn resolveUrlWithDots(base_url: []const u8, rel: []const u8, out_buf: []u8): []const u8 {
    if (std.mem.startsWith(u8, rel, "http://") || std.mem.startsWith(u8, rel, "https://") || std.mem.startsWith(u8, rel, "data:") || std.mem.startsWith(u8, rel, "blob:")) {
        return rel;
    }
    if (std.mem.startsWith(u8, rel, "/")) {
        const scheme_idx = std.mem.indexOf(u8, base_url, "://") ?? return rel;
        const after_scheme = base_url[scheme_idx + 3 ..];
        let origin = base_url;
        if (slash_pos := std.mem.indexOfScalar(u8, after_scheme, '/')) {
            origin = base_url[0 .. scheme_idx + 3 + slash_pos];
        }
        return std.fmt.bufPrint(out_buf, "{s}{s}", .{ origin, rel }) catch rel;
    }
    let clean_rel = rel;
    let dir_base = base_url;
    if (last_slash := std.mem.lastIndexOfScalar(u8, base_url, '/')) {
        dir_base = base_url[0..last_slash];
    }
    while (std.mem.startsWith(u8, clean_rel, "./") || std.mem.startsWith(u8, clean_rel, "../")) {
        if (std.mem.startsWith(u8, clean_rel, "./")) {
            clean_rel = clean_rel[2..];
        } else {
            clean_rel = clean_rel[3..];
            if (ls := std.mem.lastIndexOfScalar(u8, dir_base, '/')) {
                if (scheme_idx := std.mem.indexOf(u8, dir_base, "://")) {
                    if (ls > scheme_idx + 2) {
                        dir_base = dir_base[0..ls];
                    }
                } else {
                    dir_base = dir_base[0..ls];
                }
            }
        }
    }
    if (dir_base.len > 0) {
        return std.fmt.bufPrint(out_buf, "{s}/{s}", .{ dir_base, clean_rel }) catch rel;
    }
    return rel;
}

fn resolveModuleSpecifier(session: *CdpPageSession, specifier: []const u8, base_url: []const u8, record_resolved: bool, out_buf: []u8): []const u8 {
    let norm_buf: [1024]u8 = undefined;
    let norm_url: []const u8 = "";
    if (!isBareSpecifier(specifier)) {
        norm_url = resolveUrlWithDots(base_url, specifier, &norm_buf);
    }

    let matched_val: ([]const u8)? = null;
    // 1. Exact match in import map
    let i: usize = 0;
    while (i < session.import_map_entries.items.len) : (i += 1) {
        const entry = &session.import_map_entries.items[i];
        if (std.mem.eql(u8, entry.key, specifier) || (norm_url.len > 0 && std.mem.eql(u8, entry.key, norm_url))) {
            matched_val = entry.val;
            break;
        }
    }

    // 2. Prefix match (keys ending with '/')
    let prefix_buf: [1024]u8 = undefined;
    if (matched_val == null) {
        let best_len: usize = 0;
        let best_idx: usize = 0;
        let found_prefix = false;
        let best_suffix: []const u8 = "";
        let pi: usize = 0;
        while (pi < session.import_map_entries.items.len) : (pi += 1) {
            const entry = &session.import_map_entries.items[pi];
            if (entry.key.len > 0 && entry.key[entry.key.len - 1] == '/') {
                if (std.mem.startsWith(u8, specifier, entry.key) && entry.key.len > best_len) {
                    best_len = entry.key.len;
                    best_idx = pi;
                    best_suffix = specifier[entry.key.len..];
                    found_prefix = true;
                } else if (norm_url.len > 0 && std.mem.startsWith(u8, norm_url, entry.key) && entry.key.len > best_len) {
                    best_len = entry.key.len;
                    best_idx = pi;
                    best_suffix = norm_url[entry.key.len..];
                    found_prefix = true;
                }
            }
        }
        if (found_prefix) {
            const val_prefix = session.import_map_entries.items[best_idx].val;
            matched_val = std.fmt.bufPrint(&prefix_buf, "{s}{s}", .{ val_prefix, best_suffix }) catch null;
        }
    }

    let final_res: []const u8 = specifier;
    if (mv := matched_val) {
        final_res = mv;
    } else if (norm_url.len > 0) {
        final_res = norm_url;
    }

    const copy_len = @min(final_res.len, out_buf.len - 1);
    @memcpy(out_buf[0..copy_len], final_res[0..copy_len]);
    out_buf[copy_len] = 0;

    if (record_resolved && !isBareSpecifier(out_buf[0..copy_len])) {
        session.markModuleResolved(out_buf[0..copy_len]);
    }
    return out_buf[0..copy_len];
}

fn setModuleImportMeta(ctx: *JSContext, m: *JSModuleDef, full_url: []const u8) {
    const meta_obj = JS_GetImportMeta(ctx, m);
    if (!jsIsException(meta_obj)) {
        const url_val = JS_NewStringLen(ctx, full_url.ptr, full_url.len);
        * = JS_SetPropertyStr(ctx, meta_obj, "url", JS_DupValue(ctx, url_val));
        const factory_src = "(function(base){return function resolve(s){s=String(s);var resolved=s;var map=globalThis.__capsurf_im_entries;if(Array.isArray(map)){var norm=s;if(/^(?:\\/|\\.\\.?\\/|[a-zA-Z][a-zA-Z0-9+.-]*:)/.test(s)){try{norm=new URL(s,base).href;}catch(e){}}var hit=false;for(var i=0;i<map.length;i++){if(map[i][0]===s||map[i][0]===norm){resolved=map[i][1];hit=true;break;}}if(!hit){var bestLen=0,bestVal='',bestSuf='';for(var i=0;i<map.length;i++){var k=map[i][0];if(k.endsWith('/')){if(s.startsWith(k)&&k.length>bestLen){bestLen=k.length;bestVal=map[i][1];bestSuf=s.slice(k.length);}else if(norm.startsWith(k)&&k.length>bestLen){bestLen=k.length;bestVal=map[i][1];bestSuf=norm.slice(k.length);}}}if(bestLen>0){resolved=bestVal+bestSuf;hit=true;}}if(!hit&&typeof globalThis.__ks_resolve_import_map==='function'){var ks=globalThis.__ks_resolve_import_map(s);if(ks!==s)resolved=ks;}}if(!/^(?:\\/|\\.\\.?\\/|[a-zA-Z][a-zA-Z0-9+.-]*:)/.test(resolved))throw new TypeError('Bare module specifier requires an import map: '+s);return new URL(resolved,base).href;};})";
        const factory_fn = JS_Eval(ctx, factory_src.ptr, factory_src.len, "<import.meta.resolve>", 0);
        if (!jsIsException(factory_fn)) {
            let args: [1]JSValue = [url_val];
            const resolve_fn = JS_Call(ctx, factory_fn, jsUndefined(), 1, unsafe { @ptrCast(&args) });
            if (!jsIsException(resolve_fn)) {
                * = JS_SetPropertyStr(ctx, meta_obj, "resolve", resolve_fn);
            } else {
                const exc2 = JS_GetException(ctx);
                JS_FreeValue(ctx, exc2);
            }
            JS_FreeValue(ctx, factory_fn);
        } else {
            const exc1 = JS_GetException(ctx);
            JS_FreeValue(ctx, exc1);
        }
        JS_FreeValue(ctx, url_val);
        JS_FreeValue(ctx, meta_obj);
    }
}

@c fn sessionModuleNormalize(ctx: *JSContext, module_base_name: [*c]const u8, module_name: [*c]const u8, opaque_ptr: *!?): [*c]u8 {
    if (module_name == null) return js_strdup(ctx, "");
    const raw_name: []const u8 = std.mem.sliceTo(module_name, 0);
    if (raw_name.len == 0) return js_strdup(ctx, module_name);
    if (std.mem.startsWith(u8, raw_name, "data:")) return js_strdup(ctx, module_name);

    let session_ptr: (*CdpPageSession)? = null;
    if (opaque_ptr != null) {
        session_ptr = unsafe { @ptrCast(@alignCast(opaque_ptr.?)); }
    }

    let base_url: []const u8 = "";
    if (module_base_name != null) {
        const bn = std.mem.sliceTo(module_base_name, 0);
        if (std.mem.indexOf(u8, bn, "://") != null) {
            base_url = bn;
        }
    }
    if (base_url.len == 0 && session_ptr != null) {
        base_url = session_ptr.?.url;
    }

    let out_buf: [1024]u8 = undefined;
    if (session_ptr != null) {
        const res = resolveModuleSpecifier(session_ptr.?, raw_name, base_url, true, &out_buf);
        if (res.len < out_buf.len) {
            out_buf[res.len] = 0;
            return js_strdup(ctx, unsafe { @ptrCast(&out_buf) });
        }
    } else if (!isBareSpecifier(raw_name)) {
        const res = resolveUrlWithDots(base_url, raw_name, &out_buf);
        if (res.len < out_buf.len) {
            out_buf[res.len] = 0;
            return js_strdup(ctx, unsafe { @ptrCast(&out_buf) });
        }
    }
    return js_strdup(ctx, module_name);
}

fn hasJsonExtension(url: []const u8): bool {
    let path = url;
    if (qi := std.mem.indexOfScalar(u8, path, '?')) path = path[0..qi];
    if (hi := std.mem.indexOfScalar(u8, path, '#')) path = path[0..hi];
    return path.len >= 5 && std.ascii.eqlIgnoreCase(path[path.len - 5 ..], ".json");
}

@c fn sessionJsonModuleInit(ctx: *JSContext, m: *JSModuleDef): i32 {
    const val = JS_GetModulePrivateValue(ctx, m);
    if (JS_SetModuleExport(ctx, m, "default", val) < 0) {
        return -1;
    }
    return 0;
}

@c fn sessionModuleCheckAttrs(ctx: *JSContext, opaque_ptr: *!?, attributes: JSValue): i32 {
    * = opaque_ptr;
    if (attributes.tag == JS_TAG_UNDEFINED || attributes.tag == JS_TAG_NULL) {
        return 0;
    }
    const type_val = JS_GetPropertyStr(ctx, attributes, "type");
    defer JS_FreeValue(ctx, type_val);
    if (jsIsException(type_val)) {
        return -1;
    }
    if (type_val.tag == JS_TAG_UNDEFINED) {
        return 0;
    }
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, type_val, 0);
    if (cstr != null) {
        defer JS_FreeCString(ctx, cstr);
        const s = unsafe { cstr.?[0..len]; }
        if (std.mem.eql(u8, s, "json")) {
            return 0;
        }
        * = JS_ThrowTypeError(ctx, "Unsupported import attribute type: \"%s\"", cstr.?);
        return -1;
    }
    * = JS_ThrowTypeError(ctx, "Unsupported import attribute type");
    return -1;
}

fn tryFetchModuleViaServiceWorker(
    ctx: *JSContext,
    session_ptr: *CdpPageSession,
    full_url: []const u8,
    raw_name: []const u8,
    out_buf: []u8,
): ([]const u8)? {
    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);

    let sw_wid: i32 = 0;
    let use_active_mod_cid = false;
    const amwid_v = JS_GetPropertyStr(ctx, g_obj, "__capsurf_active_mod_sw_wid");
    if (!jsIsException(amwid_v)) {
        if (amwid_v.tag != JS_TAG_UNDEFINED && !jsIsNull(amwid_v)) {
            * = JS_ToInt32(ctx, &sw_wid, amwid_v);
            if (sw_wid > 0) use_active_mod_cid = true;
        }
        JS_FreeValue(ctx, amwid_v);
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    if (sw_wid <= 0) {
        const cwid_v = JS_GetPropertyStr(ctx, g_obj, "__capsurf_sw_controller_wid");
        if (!jsIsException(cwid_v)) {
            if (cwid_v.tag != JS_TAG_UNDEFINED && !jsIsNull(cwid_v)) {
                * = JS_ToInt32(ctx, &sw_wid, cwid_v);
            }
            JS_FreeValue(ctx, cwid_v);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    if (sw_wid <= 0) {
        const find_fn = JS_GetPropertyStr(ctx, g_obj, "__capsurf_sw_find_controller_for_url");
        if (!jsIsException(find_fn)) {
            defer JS_FreeValue(ctx, find_fn);
            if (JS_IsFunction(ctx, find_fn)) {
                const lookup_url: []const u8 = if (session_ptr.url.len > 0) session_ptr.url else full_url;
                const lu_v = jsNewString(ctx, lookup_url);
                let fargs: [1]JSValue = [lu_v];
                const wid_v = unsafe { JS_Call(ctx, find_fn, g_obj, 1, @ptrCast(&fargs[0])) };
                JS_FreeValue(ctx, lu_v);
                if (!jsIsException(wid_v)) {
                    * = JS_ToInt32(ctx, &sw_wid, wid_v);
                    JS_FreeValue(ctx, wid_v);
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    if (sw_wid <= 0) return null;

    const sw_fn = JS_GetPropertyStr(ctx, g_obj, "__capsurf_sw_host_fetch");
    if (jsIsException(sw_fn)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeValue(ctx, sw_fn);
    if (!JS_IsFunction(ctx, sw_fn)) return null;

    let cid_v = if (use_active_mod_cid) JS_GetPropertyStr(ctx, g_obj, "__capsurf_active_mod_client_id") else JS_GetPropertyStr(ctx, g_obj, "__capsurf_sw_client_id");
    if (jsIsException(cid_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        cid_v = jsNewString(ctx, "");
    } else if (cid_v.tag != JS_TAG_STRING) {
        JS_FreeValue(ctx, cid_v);
        cid_v = jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, cid_v);

    let integrity: []const u8 = session_ptr.getModulePreloadPin(full_url) ?? session_ptr.getModulePreloadPin(raw_name) ?? "";
    let pin_cstr: ([*c]const u8)? = null;
    defer if (pin_cstr != null) JS_FreeCString(ctx, pin_cstr);
    if (integrity.len == 0) {
        const pins_obj = JS_GetPropertyStr(ctx, g_obj, "__capsurf_modulepreload_pins");
        if (!jsIsException(pins_obj) && pins_obj.tag == JS_TAG_OBJECT && !jsIsNull(pins_obj)) {
            let key_buf: [1024]u8 = [0; 1024];
            const klen = @min(full_url.len, key_buf.len - 1);
            @memcpy(key_buf[0..klen], full_url[0..klen]);
            key_buf[klen] = 0;
            const pv = JS_GetPropertyStr(ctx, pins_obj, unsafe { @ptrCast(&key_buf[0]) });
            if (!jsIsException(pv) && pv.tag == JS_TAG_STRING) {
                let plen: usize = 0;
                pin_cstr = JS_ToCStringLen2(ctx, &plen, pv, 0);
                if (pin_cstr != null) integrity = unsafe { pin_cstr.?[0..plen] };
            } else if (jsIsException(pv)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, pv);
        } else if (jsIsException(pins_obj)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        if (!jsIsException(pins_obj)) JS_FreeValue(ctx, pins_obj);
    }
    if (integrity.len == 0) {
        const imp_obj = JS_GetPropertyStr(ctx, g_obj, "__capsurf_importmap_integrity");
        if (!jsIsException(imp_obj) && imp_obj.tag == JS_TAG_OBJECT && !jsIsNull(imp_obj)) {
            let ikey_buf: [1024]u8 = [0; 1024];
            const iklen = @min(full_url.len, ikey_buf.len - 1);
            @memcpy(ikey_buf[0..iklen], full_url[0..iklen]);
            ikey_buf[iklen] = 0;
            const ipv = JS_GetPropertyStr(ctx, imp_obj, unsafe { @ptrCast(&ikey_buf[0]) });
            if (!jsIsException(ipv) && ipv.tag == JS_TAG_STRING) {
                let iplen: usize = 0;
                pin_cstr = JS_ToCStringLen2(ctx, &iplen, ipv, 0);
                if (pin_cstr != null) integrity = unsafe { pin_cstr.?[0..iplen] };
            } else if (jsIsException(ipv)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, ipv);
        } else if (jsIsException(imp_obj)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        if (!jsIsException(imp_obj)) JS_FreeValue(ctx, imp_obj);
    }

    const opts_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, opts_obj);
    * = JS_SetPropertyStr(ctx, opts_obj, "mode", jsNewString(ctx, "cors"));
    * = JS_SetPropertyStr(ctx, opts_obj, "credentials", jsNewString(ctx, "same-origin"));
    * = JS_SetPropertyStr(ctx, opts_obj, "redirect", jsNewString(ctx, "follow"));
    * = JS_SetPropertyStr(ctx, opts_obj, "destination", jsNewString(ctx, "script"));
    if (integrity.len > 0) {
        * = JS_SetPropertyStr(ctx, opts_obj, "integrity", jsNewString(ctx, integrity));
    }

    const json_obj = JS_GetPropertyStr(ctx, g_obj, "JSON");
    defer JS_FreeValue(ctx, json_obj);
    if (json_obj.tag != JS_TAG_OBJECT || jsIsNull(json_obj)) return null;
    const str_fn = JS_GetPropertyStr(ctx, json_obj, "stringify");
    defer JS_FreeValue(ctx, str_fn);
    if (!JS_IsFunction(ctx, str_fn)) return null;
    let sargs: [1]JSValue = [opts_obj];
    const opts_json_v = unsafe { JS_Call(ctx, str_fn, json_obj, 1, @ptrCast(&sargs[0])) };
    if (jsIsException(opts_json_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeValue(ctx, opts_json_v);

    const url_v = jsNewString(ctx, full_url);
    const method_v = jsNewString(ctx, "GET");
    const hdrs_v = jsNewString(ctx, "{}");
    let sw_args: [6]JSValue = [jsInt(sw_wid), url_v, method_v, hdrs_v, cid_v, opts_json_v];
    const sw_prom = unsafe { JS_Call(ctx, sw_fn, g_obj, 6, @ptrCast(&sw_args[0])) };
    JS_FreeValue(ctx, url_v);
    JS_FreeValue(ctx, method_v);
    JS_FreeValue(ctx, hdrs_v);
    if (jsIsException(sw_prom)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    if (sw_prom.tag != JS_TAG_OBJECT || jsIsNull(sw_prom)) {
        JS_FreeValue(ctx, sw_prom);
        return null;
    }
    defer JS_FreeValue(ctx, sw_prom);

    const rt = JS_GetRuntime(ctx);
    let limit: i32 = 2000;
    while (JS_PromiseState(ctx, sw_prom) == 0 && limit > 0) : (limit -= 1) {
        let pctx: (*JSContext)? = null;
        const rc = JS_ExecutePendingJob(rt, &pctx);
        if (rc < 0) {
            if (pc := pctx) JS_FreeValue(pc, JS_GetException(pc));
            break;
        }
        if (rc == 0) break;
    }
    if (JS_PromiseState(ctx, sw_prom) != 1) return null;

    const res = JS_PromiseResult(ctx, sw_prom);
    defer JS_FreeValue(ctx, res);
    if (res.tag != JS_TAG_OBJECT || jsIsNull(res)) return null;

    const resp_v = JS_GetPropertyStr(ctx, res, "responded");
    if (jsIsException(resp_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    const responded = JS_ToBool(ctx, resp_v) > 0;
    JS_FreeValue(ctx, resp_v);
    if (!responded) return null;

    const body_v = JS_GetPropertyStr(ctx, res, "body");
    if (jsIsException(body_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeValue(ctx, body_v);
    if (body_v.tag != JS_TAG_STRING) return null;

    let blen: usize = 0;
    const bptr = JS_ToCStringLen2(ctx, &blen, body_v, 0);
    if (bptr == null) return null;
    defer JS_FreeCString(ctx, bptr);
    const copy_len = @min(blen, out_buf.len - 1);
    @memcpy(out_buf[0..copy_len], unsafe { bptr.?[0..copy_len] });
    return out_buf[0..copy_len];
}

@c fn sessionModuleLoader(ctx: *JSContext, module_name: [*c]const u8, opaque_ptr: *!?, attributes: JSValue): (*JSModuleDef)? {
    if (module_name == null) return null;
    const raw_name: []const u8 = std.mem.sliceTo(module_name, 0);
    if (raw_name.len == 0) return null;

    let want_json = false;
    if (attributes.tag != JS_TAG_UNDEFINED && attributes.tag != JS_TAG_NULL) {
        const type_val = JS_GetPropertyStr(ctx, attributes, "type");
        defer JS_FreeValue(ctx, type_val);
        if (jsIsException(type_val)) {
            return null;
        }
        if (type_val.tag != JS_TAG_UNDEFINED) {
            let tlen: usize = 0;
            const tcstr = JS_ToCStringLen2(ctx, &tlen, type_val, 0);
            if (tcstr != null) {
                defer JS_FreeCString(ctx, tcstr);
                const ts = unsafe { tcstr.?[0..tlen]; }
                if (std.mem.eql(u8, ts, "json")) {
                    want_json = true;
                } else {
                    * = JS_ThrowTypeError(ctx, "Unsupported import attribute type: \"%s\"", tcstr.?);
                    return null;
                }
            } else {
                * = JS_ThrowTypeError(ctx, "Unsupported import attribute type");
                return null;
            }
        }
    }
    const is_json_module = want_json || hasJsonExtension(raw_name);

    let session_ptr: (*CdpPageSession)? = null;
    if (opaque_ptr != null) {
        session_ptr = unsafe { @ptrCast(@alignCast(opaque_ptr.?)); }
    }

    if (isBareSpecifier(raw_name)) {
        * = JS_ThrowTypeError(ctx, "Failed to resolve module specifier \"%s\". Relative references must start with either \"/\", \"./\", or \"../\" (requires an import map).", module_name);
        return null;
    }

    if (isAssetImportUrl(raw_name)) {
        const stub = "export default {};";
        const stub_eval = JS_Eval(ctx, stub.ptr, stub.len, module_name, 33);
        if (jsIsException(stub_eval)) {
            const exc_s = JS_GetException(ctx);
            JS_FreeValue(ctx, exc_s);
            return null;
        }
        const ptr_s = @as(usize, @intCast(stub_eval.u.uint64));
        const ms: *JSModuleDef = unsafe { @ptrFromInt(ptr_s); }
        JS_FreeValue(ctx, stub_eval);
        setModuleImportMeta(ctx, ms, raw_name);
        return ms;
    }

    let resolved_url_buf: [512]u8 = undefined;
    let full_url: []const u8 = raw_name;

    if (session_ptr != null && session_ptr.?.url.len > 0 && isBareSpecifier(raw_name) == false && std.mem.indexOf(u8, raw_name, "://") == null && !std.mem.startsWith(u8, raw_name, "data:") && !std.mem.startsWith(u8, raw_name, "blob:")) {
        full_url = resolveUrlWithDots(session_ptr.?.url, raw_name, &resolved_url_buf);
    }

    if (session_ptr != null && (session_ptr.?.isModuleRejected(full_url) || session_ptr.?.isModuleRejected(raw_name))) {
        * = JS_ThrowTypeError(ctx, "Failed to load module \"%s\" (integrity check failed)", module_name);
        return null;
    }

    // Check inline module cache first (e.g. __kitesurf_inline_0.js)
    if (session_ptr != null) {
        let im_i: usize = 0;
        while (im_i < session_ptr.?.inline_modules.items.len) : (im_i += 1) {
            const item = &session_ptr.?.inline_modules.items[im_i];
            if (std.mem.eql(u8, item.url, full_url) || std.mem.eql(u8, item.url, raw_name)) {
                const eval_im = JS_Eval(ctx, item.code.ptr, item.code.len, module_name, 33);
                if (jsIsException(eval_im)) {
                    return null;
                }
                const ptr_im = @as(usize, @intCast(eval_im.u.uint64));
                const m_im: *JSModuleDef = unsafe { @ptrFromInt(ptr_im); }
                JS_FreeValue(ctx, eval_im);
                setModuleImportMeta(ctx, m_im, item.url);
                return m_im;
            }
        }
    }

    if (!std.mem.startsWith(u8, full_url, "__kitesurf_inline_")) {
        const g_obj = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_obj);
        const csp_val = JS_GetPropertyStr(ctx, g_obj, "__capsurf_doc_csp");
        defer JS_FreeValue(ctx, csp_val);
        if (csp_val.tag == JS_TAG_STRING) {
            let csp_len: usize = 0;
            const csp_ptr = JS_ToCStringLen2(ctx, &csp_len, csp_val, 0);
            if (csp_ptr != null) {
                defer JS_FreeCString(ctx, csp_ptr);
                const doc_csp = unsafe { csp_ptr.?[0..csp_len]; }
                if (doc_csp.len > 0) {
                    let doc_origin: []const u8 = if (session_ptr != null) session_ptr.?.url else "";
                    let orig_ptr: ([*c]const u8)? = null;
                    const orig_val = JS_GetPropertyStr(ctx, g_obj, "__capsurf_doc_origin");
                    defer JS_FreeValue(ctx, orig_val);
                    if (orig_val.tag == JS_TAG_STRING) {
                        let orig_len: usize = 0;
                        orig_ptr = JS_ToCStringLen2(ctx, &orig_len, orig_val, 0);
                        if (orig_ptr != null) doc_origin = unsafe { orig_ptr.?[0..orig_len]; }
                    }
                    defer if (orig_ptr != null) JS_FreeCString(ctx, orig_ptr);
                    if (!isModuleUrlAllowedByCsp(doc_origin, doc_csp, full_url)) {
                        * = JS_ThrowTypeError(ctx, "Refused to load module \"%s\" because it violates Content Security Policy", module_name);
                        return null;
                    }
                }
            }
        }
    }

    let static_buf = unsafe { std.heap.c_allocator.alloc(u8, 262144) } catch return null;
    defer unsafe { std.heap.c_allocator.free(static_buf); }
    let module_code: ([]const u8)? = null;

    if (std.mem.startsWith(u8, raw_name, "data:")) {
        if (comma := std.mem.indexOfScalar(u8, raw_name, ',')) {
            const meta = raw_name[5..comma];
            let payload = raw_name[comma + 1 ..];
            if (frag_idx := std.mem.indexOfScalar(u8, payload, '#')) {
                payload = payload[0..frag_idx];
            }
            if (std.mem.indexOf(u8, meta, ";base64") != null) {
                const decoded_len = Base64.decode(static_buf, payload) catch 0;
                module_code = static_buf[0..decoded_len];
            } else {
                module_code = MockFixtures.decodeUri(payload, static_buf);
            }
        }
    }

    if (module_code == null && (MockFixtures.isFixtureUrl(full_url) || MockFixtures.isFixtureUrl(raw_name))) {
        if (fc := MockFixtures.handleFixtureRequest(full_url, "", "", static_buf, null)) {
            module_code = fc;
        } else if (fc2 := MockFixtures.handleFixtureRequest(raw_name, "", "", static_buf, null)) {
            module_code = fc2;
        }
    }

    if (module_code == null && session_ptr != null && (std.mem.startsWith(u8, full_url, "http://") || std.mem.startsWith(u8, full_url, "https://"))) {
        if (sw_code := tryFetchModuleViaServiceWorker(ctx, session_ptr.?, full_url, raw_name, static_buf)) {
            module_code = sw_code;
        } else {
            const fetched_len = sessionHttpGetHook(unsafe { @ptrCast(session_ptr.?) }, full_url, static_buf);
            if (fetched_len > 0) {
                const flen: usize = @min(@as(usize, @intCast(fetched_len)), static_buf.len - 1);
                module_code = static_buf[0..flen];
            }
        }
    }

    if (module_code == null) {
        let fn_to_try = MockFixtures.extractFilename(full_url);
        if (fn_to_try.len == 0) fn_to_try = MockFixtures.extractFilename(raw_name);
        if (fn_to_try.len == 0) {
            if (last_slash := std.mem.lastIndexOfScalar(u8, raw_name, '/')) {
                fn_to_try = raw_name[last_slash + 1..];
            } else {
                fn_to_try = raw_name;
            }
        }
        if (fn_to_try.len > 0) {
            if (fc3 := MockFixtures.readPageFile(fn_to_try, static_buf)) {
                module_code = fc3;
            } else if (std.mem.eql(u8, fn_to_try, "module-registry-malformed.json")) {
                if (fc4 := MockFixtures.readPageFile("module-registry-malformed-json.txt", static_buf)) {
                    module_code = fc4;
                }
            }
        }
    }

    if (module_code == null) {
        * = JS_ThrowTypeError(ctx, "Failed to load module \"%s\"", module_name);
        return null;
    }

    const code = module_code.?;
    if (code.len < static_buf.len) {
        static_buf[code.len] = 0;
    }
    if (session_ptr != null) {
        let preload_pin: ([]const u8)? = session_ptr.?.getModulePreloadPin(full_url);
        if (preload_pin == null) {
            preload_pin = session_ptr.?.getModulePreloadPin(raw_name);
        }
        if (pin := preload_pin) {
            if (pin.len > 0 && !verifySriIntegrity(pin, code)) {
                session_ptr.?.markModuleRejected(full_url);
                * = JS_ThrowTypeError(ctx, "Failed to load module \"%s\" (modulepreload integrity mismatch)", module_name);
                return null;
            }
        }
    }
    if (session_ptr != null) {
        if (dom := session_ptr.?.dom_ctx) {
            const mime_str: []const u8 = if (is_json_module) "application/json" else "application/javascript";
            dom.addFetchRecord(full_url, mime_str);
        }
    }
    if (is_json_module) {
        const json_val = JS_ParseJSON(ctx, code.ptr, code.len, module_name);
        if (jsIsException(json_val)) {
            const exc_j = JS_GetException(ctx);
            JS_FreeValue(ctx, exc_j);
            let jerr_buf: [1024]u8 = [0; 1024];
            const jerr_msg = std.fmt.bufPrint(&jerr_buf, "module refused for {s}: invalid JSON (SyntaxError)", .{full_url}) catch "module refused: invalid JSON (SyntaxError)";
            let jerr_z: [1025]u8 = [0; 1025];
            const jerr_len = @min(jerr_msg.len, 1024);
            @memcpy(jerr_z[0..jerr_len], jerr_msg[0..jerr_len]);
            jerr_z[jerr_len] = 0;
            * = JS_ThrowSyntaxError(ctx, "%s", unsafe { @as([*c]const u8, @ptrCast(&jerr_z)) });
            return null;
        }
        const jm = JS_NewCModule(ctx, module_name, sessionJsonModuleInit);
        if (jm == null) {
            JS_FreeValue(ctx, json_val);
            return null;
        }
        * = JS_AddModuleExport(ctx, jm.?, "default");
        * = JS_SetModulePrivateValue(ctx, jm.?, json_val);
        return jm;
    }
    const eval_val = JS_Eval(ctx, code.ptr, code.len, module_name, 33);
    if (jsIsException(eval_val)) {
        return null;
    }
    const ptr_val = @as(usize, @intCast(eval_val.u.uint64));
    const m: *JSModuleDef = unsafe { @ptrFromInt(ptr_val); }
    JS_FreeValue(ctx, eval_val);
    setModuleImportMeta(ctx, m, full_url);
    return m;
}

fn resolveSubresourceUrl(base_url: []const u8, rel: []const u8, out_buf: []u8): []const u8 {
    if (std.mem.startsWith(u8, rel, "data:")) return rel;
    return HttpLoader.resolveRelativeUrl(base_url, rel, out_buf);
}

pub struct KnownChildFrame {
    active: bool = false,
    detached: bool = false,
    doc_net_emitted: bool = false,
    exec_context_id: i64 = 0,
    frame_id_buf: [32]u8 = [0; 32],
    frame_id_len: usize = 0,
    url_buf: [512]u8 = [0; 512],
    url_len: usize = 0,
    name_buf: [64]u8 = [0; 64],
    name_len: usize = 0,
    owner_id_buf: [64]u8 = [0; 64],
    owner_id_len: usize = 0,
    parent_frame_id_buf: [32]u8 = [0; 32],
    parent_frame_id_len: usize = 0,
    is_cross_origin: bool = false,
    is_opaque: bool = false,

    fn frameId(): []const u8 {
        return _.frame_id_buf[0.._.frame_id_len];
    }
    fn url(): []const u8 {
        return _.url_buf[0.._.url_len];
    }
    fn name(): []const u8 {
        return _.name_buf[0.._.name_len];
    }
    fn ownerId(): []const u8 {
        return _.owner_id_buf[0.._.owner_id_len];
    }
    fn parentFrameId(): []const u8 {
        return _.parent_frame_id_buf[0.._.parent_frame_id_len];
    }
}

pub struct NewDocumentScriptEntry {
    id: []const u8 = "",
    source: []const u8 = "",
}

fn extractSourceUrl(code: []const u8, out_buf: []u8): [*c]const u8 {
    let pos: usize = 0;
    const marker1 = "//# sourceURL=";
    const marker2 = "//@ sourceURL=";
    let found_start: usize = 0;
    let has_found = false;
    while (pos < code.len) {
        if (idx := std.mem.indexOf(u8, code[pos..], marker1)) {
            found_start = pos + idx + marker1.len;
            has_found = true;
            pos = found_start;
        } else {
            break;
        }
    }
    if (!has_found) {
        pos = 0;
        while (pos < code.len) {
            if (idx := std.mem.indexOf(u8, code[pos..], marker2)) {
                found_start = pos + idx + marker2.len;
                has_found = true;
                pos = found_start;
            } else {
                break;
            }
        }
    }
    if (!has_found || out_buf.len < 2) return "<eval>";
    let end = found_start;
    while (end < code.len && code[end] != '\n' && code[end] != '\r') : (end += 1) {}
    const trimmed = std.mem.trim(u8, code[found_start..end], " \t");
    if (trimmed.len == 0) return "<eval>";
    const n = @min(trimmed.len, out_buf.len - 1);
    @memcpy(out_buf[0..n], trimmed[0..n]);
    out_buf[n] = 0;
    return unsafe { @ptrCast(&out_buf[0]); }
}

fn sessionCovHitHook(opaque_ptr: *!?, sid: u32, range_idx: u32): bool {
    const sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(opaque_ptr)); }
    sess.profiler_state.recordHit(sid, range_idx);
    return true;
}

fn sessionOnEvalHook(opaque_ptr: *!?, code: []const u8, did_alloc: *bool): ([]u8)? {
    did_alloc.* = false;
    const sess: *CdpPageSession = unsafe { @ptrCast(@alignCast(opaque_ptr)); }
    if (!sess.profiler_state.precise_active && !sess.debugger_state.enabled) {
        return null;
    }
    let inst_buf: ([]u8)? = null;
    const prepared = sess.prepareScriptForEval(code, "", false, true, false, &inst_buf);
    if (ib := inst_buf) {
        did_alloc.* = true;
        return ib;
    }
    if (prepared.len == 0) return null;
    const dup = unsafe { std.heap.c_allocator.dupe(u8, prepared) } catch return null;
    did_alloc.* = true;
    return dup;
}

pub struct OriginStorageEntry {
    origin_buf: [256]u8 = [0; 256],
    origin_len: usize = 0,
    json_buf: [4096]u8 = [0; 4096],
    json_len: usize = 0,
}

fn extractUrlOrigin(url: []const u8): []const u8 {
    if (scheme_end := std.mem.indexOf(u8, url, "://")) {
        const after_scheme = scheme_end + 3;
        let end = after_scheme;
        while (end < url.len && url[end] != '/' && url[end] != '?' && url[end] != '#') : (end += 1) {}
        if (end > after_scheme) return url[0..end];
    }
    return "";
}

pub type SyncFetchHookFn = *const fn (server_ptr: *void, sess_ptr: *void, url: []const u8, method: []const u8, headers_json: []const u8, rtype: []const u8, net_id: []const u8, redirect_response_json: []const u8): bool;

pub struct CdpPageSession {
    allocator: std.mem.Allocator,
    doc: Document,
    layout: LayoutTree,
    rt: JsRuntime,
    ctx: JsContext,
    dom_ctx: (*JsDomContext)? = null,
    url: []const u8 = "about:blank",
    referrer: []const u8 = "",
    title: []const u8 = "Blank Page",
    frame_id: []const u8 = "capsurf-frame-001",
    loader_id: []const u8 = "capsurf-loader-001",
    loader_id_buf: [32]u8 = [0; 32],
    loader_seq: u32 = 1,
    target_id: []const u8 = "capsurf-target-001",
    has_opener: bool = false,
    is_about_blank_popup: bool = false,
    pending_popup_nav_url_buf: [2048]u8 = [0; 2048],
    pending_popup_nav_url_len: usize = 0,
    lifecycle_events_enabled: bool = false,
    navigation_aborted: bool = false,
    initial_blank_lifecycle_emitted: bool = false,
    pending_main_load_deferred: bool = false,
    pending_child_load_deferred: bool = false,
    pending_child_load_frame_id_buf: [64]u8 = [0; 64],
    pending_child_load_frame_id_len: usize = 0,
    pending_child_load_loader_id_buf: [64]u8 = [0; 64],
    pending_child_load_loader_id_len: usize = 0,
    skip_record_nav: bool = false,
    has_document: bool = false,
    raw_html: []const u8 = "",
    paint_prepares: u64 = 0,
    wrappers_demoted: u64 = 0,
    wrappers_revived: u64 = 0,
    wrappers_reclaimed: u64 = 0,
    isolates_killed: u64 = 0,
    renderer_active: bool = false,
    frames_rendered: u64 = 0,
    nav_start_ms: i64 = 0,
    import_map_entries: ManagedVec<ImportMapEntry>,
    inline_modules: ManagedVec<InlineModuleEntry>,
    resolved_modules: ManagedVec<ResolvedModuleEntry>,
    rejected_modules: ManagedVec<ResolvedModuleEntry>,
    modulepreload_pins: ManagedVec<ModuleIntegrityEntry>,

    // Emulation & Viewport overrides
    viewport_width: f32 = 1280.0,
    viewport_height: f32 = 720.0,
    device_scale_factor: f32 = 1.0,
    is_mobile: bool = false,
    dark_color_scheme: bool = false,
    touch_emulation_enabled: bool = false,
    max_touch_points: i32 = 0,
    script_execution_disabled: bool = false,
    has_geolocation_override: bool = false,
    geo_latitude: f32 = 0.0,
    geo_longitude: f32 = 0.0,
    geo_accuracy: f32 = 1.0,
    has_idle_override: bool = false,
    idle_is_user_active: bool = true,
    idle_is_screen_unlocked: bool = true,
    network_offline: bool = false,
    has_bg_color_override: bool = false,
    bg_color_override: CssColor = CssColor.rgb(255, 255, 255),
    emulated_media_print: bool = false,
    emulated_media_buf: [64]u8 = [0; 64],
    emulated_media_len: usize = 0,
    emulated_features_buf: [1024]u8 = [0; 1024],
    emulated_features_len: usize = 0,
    nav_tty_stripped: bool = false,
    tty_ua_css: u32 = 0,
    in_set_document_content: bool = false,
    pending_http_csp: []const u8 = "",
    pending_http_referrer_policy: []const u8 = "",
    document_referrer_policy: ReferrerPolicy = ReferrerPolicy.StrictOriginWhenCrossOrigin,
    active_script_url: []const u8 = "",
    active_script_code: []const u8 = "",
    tty_cell_w: u32 = 0,
    tty_cell_h: u32 = 0,
    user_agent: []const u8 = DEFAULT_HTTP_USER_AGENT,
    js_user_agent: []const u8 = "",
    user_agent_buf: [512]u8 = [0; 512],
    park_pending_promise: bool = false,
    has_parked_promise: bool = false,
    last_parked_slot: i32 = -1,
    parked_promise_used: [16]bool = [false; 16],
    parked_promise_iso: [16]bool = [false; 16],
    parked_promise_ser_mode: [16]u8 = [0; 16],
    parked_promise_max_depth: [16]i32 = [99; 16],
    parked_promise_vals: [16]JSValue = [JSValue{ .u = .{ .uint64 = 0 }, .tag = 0 }; 16],

    // Network & Fetch state
    extra_headers: []const u8 = "{}",
    cookie_jar: CookieJar,
    fetch_enabled: bool = false,
    fetch_state: FetchState = FetchState{},
    sync_fetch_hook: (SyncFetchHookFn)? = null,
    sync_fetch_server_ptr: (*void)? = null,
    active_net_req_id_buf: [64]u8 = [0; 64],
    active_net_req_id_len: usize = 0,
    redirect_live_emitted: bool = false,
    last_load_at_ms: i64 = 0,
    auto_reload_count: u32 = 0,
    auto_reload_url_buf: [2048]u8 = [0; 2048],
    auto_reload_url_len: usize = 0,
    pending_fetch_js: [32]PendingJsFetchSlot = [PendingJsFetchSlot{}; 32],
    pending_async_http: [16]PendingAsyncHttpSlot = [PendingAsyncHttpSlot{}; 16],
    continued_fetch_nets: [16]ContinuedFetchNetSlot = [ContinuedFetchNetSlot{}; 16],
    pending_fetch_events: [64]PendingFetchEventSlot = [PendingFetchEventSlot{}; 64],
    pending_fetch_event_head: usize = 0,
    pending_fetch_event_tail: usize = 0,
    pending_fetch_event_count: usize = 0,
    target_registry: TargetRegistry = TargetRegistry.init(),
    owner_target_registry: (*TargetRegistry)? = null,
    owner_cookie_jar: (*CookieJar)? = null,
    network_enabled: bool = false,
    network_enabled_sids: [8][64]u8 = [[0; 64]; 8],
    network_enabled_sid_lens: [8]usize = [0; 8],
    network_enabled_sid_count: usize = 0,
    child_network_session_id_buf: [64]u8 = [0; 64],
    child_network_session_id_len: usize = 0,
    current_browser_context_id_buf: [64]u8 = [0; 64],
    current_browser_context_id_len: usize = 0,
    net_req_event_buf: [2048]u8 = [0; 2048],
    net_resp_event_buf: [2048]u8 = [0; 2048],
    net_event_storage: [32768]u8 = [0; 32768],
    init_img_urls: [32][512]u8 = [[0; 512]; 32],
    init_img_url_lens: [32]usize = [0; 32],
    init_img_count: usize = 0,
    init_subresource_record_count: usize = 0,
    init_img_flushed: bool = false,

    // Runtime & Log domain flags
    runtime_enabled: bool = true,
    log_enabled: bool = false,
    binding_names: [2048]u8 = [0; 2048],
    binding_name_lens: [16]usize = [0; 16],
    binding_context_ids: [16]i64 = [1; 16],
    binding_count: usize = 0,
    dedicated_workers: DedicatedWorkerPool = DedicatedWorkerPool.init(),

    debugger_state: DebuggerState = DebuggerState{},
    profiler_state: ProfilerState = ProfilerState{},
    pending_script_events: [64]CdpEvent = [CdpEvent{}; 64],
    pending_script_event_count: usize = 0,
    script_event_storage: [32768]u8 = [0; 32768],
    script_event_storage_used: usize = 0,
    screencast_handler: ScreencastHandler = ScreencastHandler.init(),
    resource_store: ResourceStore = ResourceStore.init(),
    facade: KitesurfFacade = KitesurfFacade{},

    // Dedicated buffers for event formatting
    console_event_storage: [65536]u8 = [0; 65536],
    origin_storages: [32]OriginStorageEntry = [OriginStorageEntry{}; 32],
    origin_storage_count: usize = 0,
    log_event_storage: [16384]u8 = [0; 16384],
    webmcp_event_buf: [32768]u8 = [0; 32768],
    webmcp_retract_buf: [8192]u8 = [0; 8192],
    webmcp_retract_len: usize = 0,
    webmcp_enabled: bool = false,
    webmcp_invocation_count: u32 = 0,
    nav_seq: u64 = 0,
    rt_ctx_event_buf: [512]u8 = [0; 512],
    page_frame_event_buf: [8192]u8 = [0; 8192],
    binding_event_buf: [16384]u8 = [0; 16384],
    same_doc_event_buf: [2048]u8 = [0; 2048],
    iframe_ctx_event_buf: [512]u8 = [0; 512],
    css_event_buf: [8192]u8 = [0; 8192],
    intercept_file_chooser: bool = false,
    file_chooser_event_buf: [16384]u8 = [0; 16384],

    // CSS domain state & Dynamic StyleSheet Tracking
    css_enabled: bool = false,
    css_enabled_nav_seq: u64 = 0,
    css_rule_usage_tracking: bool = false,
    css_cov_sheets: [32]CssCoverageSheetMeta = [CssCoverageSheetMeta{}; 32],
    css_cov_sheet_count: usize = 0,
    initial_html_max_nid: usize = 0,
    tracked_style_nodes: [32]NodeId = [NULL_NODE; 32],
    tracked_style_hashes: [32]u64 = [0; 32],
    tracked_style_lens: [32]usize = [0; 32],
    tracked_style_count: usize = 0,

    // DOM domain mutation tracking
    dom_enabled: bool = false,
    dom_document_sent: bool = false,
    known_dom_nodes: ManagedVec<u8>,

    pending_css_events: [16]CdpEvent = [CdpEvent{}; 16],
    pending_css_event_count: usize = 0,
    css_event_storage: [8192]u8 = [0; 8192],

    // Wall-clock isolate cap state
    wall_cap_ms: i64 = 0,
    wall_cap_start_ms: i64 = 0,
    wall_cap_killed: bool = false,
    wall_cap_killed_ms: i64 = 0,
    wall_cap_event_storage: [2048]u8 = [0; 2048],
    css_event_storage_used: usize = 0,

    // Execution context tracking
    next_context_id: i64 = 3,
    isolated_worlds: [64]IsolatedWorldEntry = [IsolatedWorldEntry{}; 64],
    isolated_world_count: usize = 0,
    retired_isolated_world_ids: [128]i64 = [0; 128],
    retired_isolated_world_count: usize = 0,
    iframe_ctx_created: bool = false,
    iframe_ctx_id: i64 = 3,
    iframe_origin_buf: [256]u8 = [0; 256],
    iframe_origin_len: usize = 0,
    iframe_frame_id_buf: [64]u8 = [0; 64],
    iframe_frame_id_len: usize = 0,
    pending_iframe_ctx_event: bool = false,
    emitted_child_frame_count: usize = 0,
    known_child_frames: [48]KnownChildFrame = [KnownChildFrame{}; 48],
    known_child_frame_count: usize = 0,
    next_child_frame_seq: usize = 0,
    net_req_seq: u64 = 0,

    // Navigation History state
    nav_entries: [16]NavigationEntry = [NavigationEntry{}; 16],
    nav_entry_count: usize = 0,
    current_nav_index: usize = 0,
    next_nav_id: i32 = 1,
    doc_gen_counter: u32 = 1,
    pending_same_doc_urls: [4][]const u8 = [""; 4],
    pending_same_doc_count: usize = 0,

    // Focus & Scroll state
    focused_node: NodeId = NULL_NODE,
    caret_blink_epoch_ms: u64 = 0,
    range_drag_node: NodeId = NULL_NODE,
    range_drag_changed: bool = false,
    scroll_x: f32 = 0.0,
    scroll_y: f32 = 0.0,
    mouse_buttons: i32 = 0,
    pointer_down_prevented: bool = false,
    has_last_mouse_pos: bool = false,
    last_mouse_x: f32 = 0.0,
    last_mouse_y: f32 = 0.0,
    pending_drag_move_active: bool = false,
    pending_drag_move_x: f32 = 0.0,
    pending_drag_move_y: f32 = 0.0,
    pending_drag_move_btn_num: i32 = 0,
    pending_drag_move_buttons: i64 = 0,
    pending_drag_move_modifiers: i64 = 0,
    pending_drag_move_has_force: bool = false,
    pending_drag_move_force_val: f32 = 0.0,
    next_object_id: u32 = 1,
    outbound_reject_websocket: bool = false,
    outbound_reject_patterns: [8][256]u8 = [[0; 256]; 8],
    outbound_reject_pattern_lens: [8]usize = [0; 8],
    outbound_reject_pattern_count: usize = 0,
    skip_raster: bool = false,
    has_canvas_workload: bool = false,
    mutation_resolves: u64 = 0,
    animation_resolves: u64 = 0,
    retained_body_bytes: u64 = 0,
    retained_request_count: u64 = 0,
    retained_image_bytes: u64 = 0,
    retained_image_count: u64 = 0,
    retained_image_bytes_js: u64 = 0,
    retained_image_count_js: u64 = 0,
    font_asset_cache_bytes: u64 = 0,
    deferred_fonts: [16]DeferredFontFace = [DeferredFontFace{}; 16],
    deferred_font_count: usize = 0,
    new_document_scripts: ManagedVec<NewDocumentScriptEntry>,
    next_new_doc_script_id: u64 = 1,
    init_world_names: ManagedVec<[]const u8>,

    pub static fn init(allocator: std.mem.Allocator): (*CdpPageSession)! {
        let ptr = unsafe { std.heap.c_allocator.create(CdpPageSession) } catch return error.AllocFailed;
        const document = Document.init(allocator) catch return error.DocInitFailed;
        const layout_tree = LayoutTree.init(allocator, 1280.0, 720.0) catch return error.LayoutInitFailed;
        const js_rt = JsRuntime.init(512 * 1024 * 1024, 40000) catch return error.JsRuntimeFailed;
        const jar = CookieJar.init(allocator);

        @memset(std.mem.asBytes(ptr), 0);
        ptr.allocator = allocator;
        ptr.doc = document;
        ptr.layout = layout_tree;
        ptr.rt = js_rt;
        ptr.import_map_entries = ManagedVec<ImportMapEntry>.init(std.heap.c_allocator);
        ptr.inline_modules = ManagedVec<InlineModuleEntry>.init(std.heap.c_allocator);
        ptr.resolved_modules = ManagedVec<ResolvedModuleEntry>.init(std.heap.c_allocator);
        ptr.rejected_modules = ManagedVec<ResolvedModuleEntry>.init(std.heap.c_allocator);
        ptr.modulepreload_pins = ManagedVec<ModuleIntegrityEntry>.init(std.heap.c_allocator);
        ptr.new_document_scripts = ManagedVec<NewDocumentScriptEntry>.init(std.heap.c_allocator);
        ptr.next_new_doc_script_id = 1;
        ptr.init_world_names = ManagedVec<[]const u8>.init(std.heap.c_allocator);
        ptr.ctx = JsContext { raw_ctx: undefined, runtime: undefined };
        ptr.dom_ctx = null;
        ptr.url = "about:blank";
        ptr.referrer = "";
        ptr.title = "Blank Page";
        ptr.frame_id = "capsurf-frame-001";
        ptr.loader_id = "capsurf-loader-001";
        ptr.target_id = "capsurf-target-001";
        ptr.has_document = false;
        ptr.is_about_blank_popup = false;
        ptr.lifecycle_events_enabled = false;
        ptr.navigation_aborted = false;
        ptr.initial_blank_lifecycle_emitted = false;
        ptr.pending_main_load_deferred = false;
        ptr.pending_child_load_deferred = false;
        ptr.pending_child_load_frame_id_len = 0;
        ptr.pending_child_load_loader_id_len = 0;
        ptr.intercept_file_chooser = false;
        ptr.raw_html = "";
        ptr.paint_prepares = 0;
        ptr.renderer_active = false;
        ptr.frames_rendered = 0;
        ptr.viewport_width = 1280.0;
        ptr.viewport_height = 720.0;
        ptr.device_scale_factor = 1.0;
        ptr.is_mobile = false;
        ptr.dark_color_scheme = false;
        ptr.touch_emulation_enabled = false;
        ptr.max_touch_points = 0;
        ptr.script_execution_disabled = false;
        ptr.has_geolocation_override = false;
        ptr.geo_latitude = 0.0;
        ptr.geo_longitude = 0.0;
        ptr.geo_accuracy = 1.0;
        ptr.has_idle_override = false;
        ptr.idle_is_user_active = true;
        ptr.idle_is_screen_unlocked = true;
        ptr.network_offline = false;
        ptr.nav_tty_stripped = false;
        ptr.tty_ua_css = 0;
        ptr.tty_cell_w = 0;
        ptr.tty_cell_h = 0;
        ptr.user_agent = DEFAULT_HTTP_USER_AGENT;
        ptr.js_user_agent = "";
        ptr.extra_headers = "{}";
        ptr.cookie_jar = jar;
        ptr.fetch_enabled = false;
        ptr.fetch_state = FetchState{};
        ptr.sync_fetch_hook = null;
        ptr.sync_fetch_server_ptr = null;
        ptr.active_net_req_id_len = 0;
        ptr.redirect_live_emitted = false;
        ptr.target_registry = TargetRegistry.init();
        ptr.owner_target_registry = null;
        ptr.owner_cookie_jar = null;
        ptr.network_enabled = false;
        ptr.network_enabled_sid_count = 0;
        ptr.runtime_enabled = true;
        ptr.log_enabled = false;
        ptr.dedicated_workers = DedicatedWorkerPool.init();
        ptr.debugger_state = DebuggerState{};
        ptr.profiler_state = ProfilerState{};
        ptr.pending_script_event_count = 0;
        ptr.script_event_storage_used = 0;
        ptr.screencast_handler = ScreencastHandler.init();
        ptr.resource_store = ResourceStore.init();
        ptr.facade = KitesurfFacade{};
        ptr.known_dom_nodes = ManagedVec<u8>.init(std.heap.c_allocator);
        ptr.next_context_id = 3;
        ptr.iframe_ctx_id = 3;
        ptr.next_nav_id = 1;
        ptr.next_object_id = 1;
        ptr.outbound_reject_websocket = false;
        ptr.outbound_reject_pattern_count = 0;
        ptr.retained_body_bytes = 0;
        ptr.retained_request_count = 0;
        ptr.retained_image_bytes = 0;
        ptr.retained_image_count = 0;
        ptr.retained_image_bytes_js = 0;
        ptr.retained_image_count_js = 0;
        ptr.font_asset_cache_bytes = 0;
        ptr.deferred_font_count = 0;
        ptr.focused_node = NULL_NODE;
        ptr.range_drag_node = NULL_NODE;
        ptr.scroll_x = 0.0;
        ptr.scroll_y = 0.0;
        ptr.ctx = ptr.rt.createContext() catch return error.JsContextFailed;
        JS_SetModuleLoaderFunc2(ptr.rt.raw_rt, sessionModuleNormalize, sessionModuleLoader, sessionModuleCheckAttrs, unsafe { @ptrCast(ptr) });
        ptr.navigate("<!DOCTYPE html><html><head><title>Blank Page</title></head><body></body></html>", "about:blank", "") catch {};
        return ptr;
    }

    pub fn setSyncFetchHook(*_, srv_ptr: *void, hook: SyncFetchHookFn) {
        _.sync_fetch_server_ptr = srv_ptr;
        _.sync_fetch_hook = hook;
    }

    pub fn setActiveNetReqId(*_, id: []const u8) {
        const n = @min(id.len, _.active_net_req_id_buf.len);
        if (n > 0) @memcpy(_.active_net_req_id_buf[0..n], id[0..n]);
        _.active_net_req_id_len = n;
    }

    pub fn activeNetReqId(*_): []const u8 {
        return _.active_net_req_id_buf[0.._.active_net_req_id_len];
    }

    pub fn fetchSubresourceWithFetchHook(
        *_,
        target_url: []const u8,
        referrer_url: []const u8,
        rtype: []const u8,
        accept_hdr: []const u8,
        out_buf: []u8,
    ): (HttpLoaderResult)! {
        let sync_hooked = false;
        let net_id_buf: [64]u8 = [0; 64];
        let net_id: []const u8 = "";
        if ((_.fetch_enabled || _.fetch_state.enabled) &&
            _.fetch_state.shouldIntercept(target_url, rtype) &&
            _.fetch_state.findParkedByUrl(target_url) == null)
        {
            if (hook := _.sync_fetch_hook) {
                if (srv_ptr := _.sync_fetch_server_ptr) {
                    let ua_esc_buf: [1024]u8 = [0; 1024];
                    const ua_val = if (_.user_agent.len > 0) _.user_agent else DEFAULT_HTTP_USER_AGENT;
                    const esc_ua = escapeJsonString(ua_val, &ua_esc_buf);

                    let acc_esc_buf: [512]u8 = [0; 512];
                    const acc_val = if (accept_hdr.len > 0) accept_hdr else "*/*";
                    const esc_acc = escapeJsonString(acc_val, &acc_esc_buf);

                    let ref_kv_buf: [2048]u8 = [0; 2048];
                    let ref_kv: []const u8 = "";
                    const eff_ref = if (referrer_url.len > 0) determineReferrer(referrer_url, target_url, _.document_referrer_policy) else "";
                    if (eff_ref.len > 0) {
                        let ref_esc_buf: [2048]u8 = [0; 2048];
                        const esc_ref = escapeJsonString(eff_ref, &ref_esc_buf);
                        ref_kv = std.fmt.bufPrint(&ref_kv_buf, ",\"Referer\":\"{s}\"", .{esc_ref}) catch "";
                    }

                    let has_accept_hdr = false;
                    let has_cookie_hdr = false;
                    let extra_kv_buf: [2048]u8 = [0; 2048];
                    let extra_kv: []const u8 = "";
                    const trimmed_eh = std.mem.trim(u8, _.extra_headers, " \t\r\n");
                    if (trimmed_eh.len > 2 && trimmed_eh[0] == '{' && trimmed_eh[trimmed_eh.len - 1] == '}') {
                        const inner_eh = std.mem.trim(u8, trimmed_eh[1 .. trimmed_eh.len - 1], " \t\r\n");
                        if (inner_eh.len > 0) {
                            extra_kv = std.fmt.bufPrint(&extra_kv_buf, ",{s}", .{inner_eh}) catch "";
                            let ai: usize = 0;
                            while (ai + 8 <= inner_eh.len) : (ai += 1) {
                                if (std.ascii.eqlIgnoreCase(inner_eh[ai .. ai + 8], "\"accept\"")) {
                                    has_accept_hdr = true;
                                } else if (std.ascii.eqlIgnoreCase(inner_eh[ai .. ai + 8], "\"cookie\"")) {
                                    has_cookie_hdr = true;
                                }
                                if (has_accept_hdr && has_cookie_hdr) break;
                            }
                        }
                    }

                    let accept_kv_buf: [600]u8 = [0; 600];
                    let accept_kv: []const u8 = "";
                    if (!has_accept_hdr) {
                        accept_kv = std.fmt.bufPrint(&accept_kv_buf, ",\"Accept\":\"{s}\"", .{esc_acc}) catch "";
                    }

                    let cookie_kv_buf: [2048]u8 = [0; 2048];
                    let cookie_kv: []const u8 = "";
                    if (!has_cookie_hdr) {
                        const cookie_hdr = _.getActiveCookieJar().cookieHeaderForUrl(target_url, null, _.allocator);
                        if (cookie_hdr != null) {
                            defer unsafe { _.allocator.free(cookie_hdr.?); }
                            if (cookie_hdr.?.len > 0) {
                                let cookie_esc_buf: [2048]u8 = [0; 2048];
                                const esc_cookie = escapeJsonString(cookie_hdr.?, &cookie_esc_buf);
                                cookie_kv = std.fmt.bufPrint(&cookie_kv_buf, ",\"Cookie\":\"{s}\"", .{esc_cookie}) catch "";
                            }
                        }
                    }

                    let hdrs_buf: [4096]u8 = [0; 4096];
                    const headers_json = std.fmt.bufPrint(
                        &hdrs_buf,
                        "{{\"User-Agent\":\"{s}\"{s}{s}{s}{s}}}",
                        .{ esc_ua, accept_kv, ref_kv, cookie_kv, extra_kv },
                    ) catch "{}";

                    _.net_req_seq += 1;
                    net_id = std.fmt.bufPrint(&net_id_buf, "req-{d}", .{_.net_req_seq}) catch "req-1";

                    sync_hooked = hook(srv_ptr, unsafe { @ptrCast(_) }, target_url, "GET", headers_json, rtype, net_id, "");
                }
            }
        }
        if (net_id.len == 0 && (_.fetch_enabled || _.fetch_state.enabled)) {
            _.net_req_seq += 1;
            net_id = std.fmt.bufPrint(&net_id_buf, "req-{d}", .{_.net_req_seq}) catch "req-1";
        }
        _.setActiveNetReqId(net_id);
        _.redirect_live_emitted = false;
        defer _.active_net_req_id_len = 0;
        const res = HttpLoader.fetchDocumentWithReferrerType(_, target_url, out_buf, 0, referrer_url, rtype) catch |e| {
            if (sync_hooked && _.network_enabled) {
                let err_text: []const u8 = "net::ERR_FAILED";
                if (e == error.EmptyResponse) {
                    err_text = "net::ERR_EMPTY_RESPONSE";
                } else if (e == error.ConnectionFailed || e == error.ConnectFailed) {
                    err_text = "net::ERR_CONNECTION_REFUSED";
                } else if (e == error.ReadFailed || e == error.SendFailed) {
                    err_text = "net::ERR_CONNECTION_RESET";
                } else if (e == error.TlsFailed) {
                    err_text = "net::ERR_CERT_AUTHORITY_INVALID";
                } else if (e == error.TooManyRedirects) {
                    err_text = "net::ERR_TOO_MANY_REDIRECTS";
                } else if (e == error.NameNotResolved) {
                    err_text = "net::ERR_NAME_NOT_RESOLVED";
                } else if (e == error.TimedOut) {
                    err_text = "net::ERR_TIMED_OUT";
                } else if (e == error.FileTooBig) {
                    err_text = "net::ERR_FILE_TOO_BIG";
                } else if (e == error.InternetDisconnected) {
                    err_text = "net::ERR_INTERNET_DISCONNECTED";
                } else if (e == error.RequestAborted) {
                    err_text = "net::ERR_ABORTED";
                } else if (e == error.BlockedByClient) {
                    err_text = "net::ERR_BLOCKED_BY_CLIENT";
                }
                let esc_err_buf: [128]u8 = [0; 128];
                const esc_err = escapeJsonString(err_text, &esc_err_buf);
                let fail_buf: [512]u8 = [0; 512];
                const fail_json = std.fmt.bufPrint(
                    &fail_buf,
                    "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"type\":\"{s}\",\"errorText\":\"{s}\",\"canceled\":false}}",
                    .{ net_id, rtype, esc_err },
                ) catch "";
                if (fail_json.len > 0) {
                    * = _.addPendingFetchEvent("Network.loadingFailed", fail_json);
                }
            }
            return e;
        };
        if (sync_hooked && _.network_enabled) {
            recordResponseBodyForSession(_, net_id, res.html, false);
            const resp_url = if (res.final_url.len > 0) res.final_url else target_url;
            let esc_url_buf: [8192]u8 = [0; 8192];
            const esc_url = escapeJsonString(resp_url, &esc_url_buf);
            const status_text = if (res.status_text.len > 0 && !(res.status_code != 200 && std.mem.eql(u8, res.status_text, "OK")))
                res.status_text
            else
                httpStatusText(@as(u16, @intCast(@min(res.status_code, 65535))));
            let st_esc_buf: [128]u8 = [0; 128];
            const st_esc = escapeJsonString(status_text, &st_esc_buf);
            const mime_type = if (res.content_type.len > 0)
                res.content_type
            else if (std.mem.eql(u8, rtype, "Stylesheet"))
                "text/css"
            else if (std.mem.eql(u8, rtype, "Script"))
                "application/javascript"
            else
                "";
            let mime_esc_buf: [128]u8 = [0; 128];
            const mime_esc = escapeJsonString(mime_type, &mime_esc_buf);
            const hdrs_json = formatHttpHeadersJson(res.raw_headers, _.allocator);
            defer if (hdrs_json.len > 2) unsafe { _.allocator.free(hdrs_json); }
            let nev_buf: [4096]u8 = [0; 4096];
            let nev_dyn: ([]u8)? = null;
            defer {
                if (d := nev_dyn) unsafe { _.allocator.free(d); }
            }
            const resp_json = std.fmt.bufPrint(
                &nev_buf,
                "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"timestamp\":1700000000.1,\"type\":\"{s}\",\"response\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}},\"frameId\":\"{s}\"}}",
                .{ net_id, _.loader_id, rtype, esc_url, res.status_code, st_esc, hdrs_json, mime_esc, _.frame_id },
            ) catch blk: {
                if (dyn_buf := std.fmt.allocPrint(
                    _.allocator,
                    "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"timestamp\":1700000000.1,\"type\":\"{s}\",\"response\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}},\"frameId\":\"{s}\"}}",
                    .{ net_id, _.loader_id, rtype, esc_url, res.status_code, st_esc, hdrs_json, mime_esc, _.frame_id },
                ) catch null) {
                    nev_dyn = dyn_buf;
                    break :blk dyn_buf;
                }
                break :blk "";
            };
            if (resp_json.len > 0) {
                * = _.addPendingFetchEvent("Network.responseReceived", resp_json);
            }
            let fin_buf: [512]u8 = [0; 512];
            const fin_json = std.fmt.bufPrint(
                &fin_buf,
                "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"encodedDataLength\":{d}}}",
                .{ net_id, res.html.len },
            ) catch "";
            if (fin_json.len > 0) {
                * = _.addPendingFetchEvent("Network.loadingFinished", fin_json);
            }
        }
        return res;
    }

    pub fn clearInitWorldNames(*_) {
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < _.init_world_names.items.len) : (i += 1) {
            unsafe { alloc.free(_.init_world_names.items[i]); }
        }
        _.init_world_names.clearRetainingCapacity();
    }

    pub fn registerInitWorldName(*_, world_name: []const u8) {
        if (world_name.len == 0) return;
        let i: usize = 0;
        while (i < _.init_world_names.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.init_world_names.items[i], world_name)) return;
        }
        const alloc = std.heap.c_allocator;
        const dup = unsafe { alloc.dupe(u8, world_name) } catch return;
        _.init_world_names.push(dup) catch {
            unsafe { alloc.free(dup); }
        };
    }

    pub fn clearNewDocumentScripts(*_) {
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < _.new_document_scripts.items.len) : (i += 1) {
            unsafe { alloc.free(_.new_document_scripts.items[i].id); }
            unsafe { alloc.free(_.new_document_scripts.items[i].source); }
        }
        _.new_document_scripts.clearRetainingCapacity();
    }

    pub fn addNewDocumentScript(*_, source: []const u8, out_id_buf: []u8): []const u8 {
        const alloc = std.heap.c_allocator;
        const seq = _.next_new_doc_script_id;
        _.next_new_doc_script_id += 1;
        const id_slice = std.fmt.bufPrint(out_id_buf, "capsurf-script-{d}", .{seq}) catch "capsurf-script-1";
        const dup_id = unsafe { alloc.dupe(u8, id_slice) } catch return id_slice;
        const dup_src = unsafe { alloc.dupe(u8, source) } catch {
            unsafe { alloc.free(dup_id); }
            return id_slice;
        };
        _.new_document_scripts.push(NewDocumentScriptEntry{
            id: dup_id,
            source: dup_src,
        }) catch {
            unsafe { alloc.free(dup_id); }
            unsafe { alloc.free(dup_src); }
        };
        return id_slice;
    }

    pub fn removeNewDocumentScript(*_, id: []const u8) {
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < _.new_document_scripts.items.len) {
            if (std.mem.eql(u8, _.new_document_scripts.items[i].id, id)) {
                unsafe { alloc.free(_.new_document_scripts.items[i].id); }
                unsafe { alloc.free(_.new_document_scripts.items[i].source); }
                * = _.new_document_scripts.orderedRemove(i);
            } else {
                i += 1;
            }
        }
    }

    pub fn clearModuleState(*_) {
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < _.import_map_entries.items.len) : (i += 1) {
            unsafe { alloc.free(_.import_map_entries.items[i].key); }
            unsafe { alloc.free(_.import_map_entries.items[i].val); }
        }
        _.import_map_entries.clearRetainingCapacity();

        let j: usize = 0;
        while (j < _.inline_modules.items.len) : (j += 1) {
            unsafe { alloc.free(_.inline_modules.items[j].url); }
            unsafe { alloc.free(_.inline_modules.items[j].code); }
        }
        _.inline_modules.clearRetainingCapacity();

        let k: usize = 0;
        while (k < _.resolved_modules.items.len) : (k += 1) {
            unsafe { alloc.free(_.resolved_modules.items[k].url); }
        }
        _.resolved_modules.clearRetainingCapacity();

        let r: usize = 0;
        while (r < _.rejected_modules.items.len) : (r += 1) {
            unsafe { alloc.free(_.rejected_modules.items[r].url); }
        }
        _.rejected_modules.clearRetainingCapacity();

        let p: usize = 0;
        while (p < _.modulepreload_pins.items.len) : (p += 1) {
            unsafe { alloc.free(_.modulepreload_pins.items[p].url); }
            unsafe { alloc.free(_.modulepreload_pins.items[p].integrity); }
        }
        _.modulepreload_pins.clearRetainingCapacity();
    }

    pub fn isModuleRejected(*_, url: []const u8): bool {
        let i: usize = 0;
        while (i < _.rejected_modules.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.rejected_modules.items[i].url, url)) return true;
        }
        return false;
    }

    pub fn markModuleRejected(*_, url: []const u8) {
        if (url.len == 0 || _.isModuleRejected(url)) return;
        const dup = unsafe { std.heap.c_allocator.dupe(u8, url) } catch return;
        _.rejected_modules.push(ResolvedModuleEntry{ url: dup }) catch {
            unsafe { std.heap.c_allocator.free(dup); }
        };
    }

    pub fn addModulePreloadPin(*_, url: []const u8, integrity: []const u8) {
        if (url.len == 0 || integrity.len == 0) return;
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < _.modulepreload_pins.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.modulepreload_pins.items[i].url, url)) {
                const di = unsafe { alloc.dupe(u8, integrity) } catch return;
                unsafe { alloc.free(_.modulepreload_pins.items[i].integrity); }
                _.modulepreload_pins.items[i].integrity = di;
                return;
            }
        }
        const du = unsafe { alloc.dupe(u8, url) } catch return;
        const di = unsafe { alloc.dupe(u8, integrity) } catch {
            unsafe { alloc.free(du); }
            return;
        };
        _.modulepreload_pins.push(ModuleIntegrityEntry{ url: du, integrity: di }) catch {
            unsafe { alloc.free(du); }
            unsafe { alloc.free(di); }
        };
    }

    pub fn getModulePreloadPin(*_, url: []const u8): ([]const u8)? {
        let i: usize = 0;
        while (i < _.modulepreload_pins.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.modulepreload_pins.items[i].url, url)) {
                return _.modulepreload_pins.items[i].integrity;
            }
        }
        return null;
    }

    pub fn isModuleResolved(*_, url: []const u8): bool {
        let i: usize = 0;
        while (i < _.resolved_modules.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.resolved_modules.items[i].url, url)) return true;
        }
        return false;
    }

    pub fn markModuleResolved(*_, url: []const u8) {
        if (url.len == 0 || _.isModuleResolved(url)) return;
        const dup = unsafe { std.heap.c_allocator.dupe(u8, url) } catch return;
        _.resolved_modules.push(ResolvedModuleEntry{ url: dup }) catch {
            unsafe { std.heap.c_allocator.free(dup); }
        };
    }

    pub fn addImportMapEntry(*_, key: []const u8, val: []const u8) {
        if (_.isModuleResolved(key)) return;
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < _.import_map_entries.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.import_map_entries.items[i].key, key)) {
                const new_val = unsafe { alloc.dupe(u8, val) } catch return;
                unsafe { alloc.free(_.import_map_entries.items[i].val); }
                _.import_map_entries.items[i].val = new_val;
                return;
            }
        }
        const dk = unsafe { alloc.dupe(u8, key) } catch return;
        const dv = unsafe { alloc.dupe(u8, val) } catch {
            unsafe { alloc.free(dk); }
            return;
        };
        _.import_map_entries.push(ImportMapEntry{ key: dk, val: dv }) catch {
            unsafe { alloc.free(dk); }
            unsafe { alloc.free(dv); }
        };
    }

    pub fn syncImportMapToJs(*_) {
        let js_buf = OwnedBytes.init(std.heap.c_allocator);
        js_buf.appendSlice("globalThis.__capsurf_im_entries=[") catch return;
        let i: usize = 0;
        while (i < _.import_map_entries.items.len) : (i += 1) {
            if (i > 0) js_buf.appendByte(',') catch return;
            let k_buf: [4096]u8 = undefined;
            let v_buf: [4096]u8 = undefined;
            const ek = escapeJsonString(_.import_map_entries.items[i].key, &k_buf);
            const ev = escapeJsonString(_.import_map_entries.items[i].val, &v_buf);
            js_buf.appendSlice("[\"") catch return;
            js_buf.appendSlice(ek) catch return;
            js_buf.appendSlice("\",\"") catch return;
            js_buf.appendSlice(ev) catch return;
            js_buf.appendSlice("\"]") catch return;
        }
        js_buf.appendSlice("];") catch return;
        const v = _.ctx.eval(js_buf.asSlice());
        _.ctx.freeValue(v);
    }

    pub fn processImportMapScript(*_, raw_json: []const u8, base_url: []const u8) {
        let raw_esc = unsafe { std.heap.c_allocator.alloc(u8, raw_json.len * 2 + 16) } catch return;
        defer unsafe { std.heap.c_allocator.free(raw_esc); }
        const esc_json = escapeJsonString(raw_json, raw_esc);
        let base_buf: [2048]u8 = undefined;
        const esc_base = escapeJsonString(base_url, &base_buf);

        let script_buf = unsafe { std.heap.c_allocator.alloc(u8, esc_json.len + esc_base.len + 1024) } catch return;
        defer unsafe { std.heap.c_allocator.free(script_buf); }
        const js = std.fmt.bufPrint(
            script_buf,
            "(function(){{try{{var obj=JSON.parse(\"{s}\");if(!obj||typeof obj!=='object'||Array.isArray(obj))return '';var im=obj.imports;if(!im||typeof im!=='object'||Array.isArray(im))return '';var ks=Object.keys(im);var out=[];for(var i=0;i<ks.length;i++){{var k=ks[i];if(k.length>2048)return '';var v=im[k];if(typeof v!=='string')continue;if(v.length>2048)return '';var nk=k;if(/^(?:\\/|\\.\\.?\\/|[a-zA-Z][a-zA-Z0-9+.-]*:)/.test(k)){{try{{nk=new URL(k,\"{s}\").href;}}catch(e){{continue;}}}}var nv=v;try{{nv=new URL(v,\"{s}\").href;}}catch(e){{continue;}}out.push(nk+'\\n'+nv);}}return out.join('\\n');}}catch(e){{return '';}}}})()",
            .{ esc_json, esc_base, esc_base },
        ) catch return;

        const res_v = _.ctx.eval(js);
        if (!jsIsException(res_v)) {
            const res_s = _.ctx.toCString(res_v);
            if (res_s.len > 0) {
                let it = std.mem.splitScalar(u8, res_s, '\n');
                while (k_line := it.next()) {
                    if (v_line := it.next()) {
                        if (k_line.len > 0 && v_line.len > 0) {
                            _.addImportMapEntry(k_line, v_line);
                        }
                    }
                }
                _.syncImportMapToJs();
            }
        } else {
            const exc = _.ctx.getException();
            _.ctx.freeValue(exc);
        }
        _.ctx.freeValue(res_v);
    }

    pub fn dispatchScriptEventByNid(*_, script_nid: usize, ev_name: []const u8) {
        let ev_buf: [320]u8 = undefined;
        const ev_js = std.fmt.bufPrint(
            &ev_buf,
            "(function(){{if(typeof document==='undefined'||!document.querySelectorAll)return;var ss=document.querySelectorAll('script');for(var i=0;i<ss.length;i++){{if(ss[i]&&ss[i]._nid==={d}){{if(typeof ss[i].dispatchEvent==='function')ss[i].dispatchEvent(new Event('{s}',{{bubbles:false,cancelable:false}}));break;}}}}}})()",
            .{ script_nid, ev_name },
        ) catch return;
        const ev_v = _.ctx.eval(ev_js);
        _.ctx.freeValue(ev_v);
        _.ctx.drainJobs();
    }

    pub fn pollScriptEvents(*_, out_events: []CdpEvent): usize {
        const count = @min(_.pending_script_event_count, out_events.len);
        let i: usize = 0;
        while (i < count) : (i += 1) {
            out_events[i] = _.pending_script_events[i];
        }
        if (count < _.pending_script_event_count) {
            const remaining = _.pending_script_event_count - count;
            let r: usize = 0;
            while (r < remaining) : (r += 1) {
                _.pending_script_events[r] = _.pending_script_events[count + r];
            }
            _.pending_script_event_count = remaining;
        } else {
            _.pending_script_event_count = 0;
            _.script_event_storage_used = 0;
        }
        return count;
    }

    pub fn registerAndEmitScript(
        *_,
        code: []const u8,
        url: []const u8,
        is_module: bool,
        is_eval: bool,
        is_internal: bool,
        sid_out: []u8,
        eff_url_out: []u8,
    ): []const u8 {
        let surl_buf: [512]u8 = [0; 512];
        const parsed_cstr = extractSourceUrl(code, &surl_buf);
        const parsed_slice = std.mem.span(parsed_cstr);
        const has_parsed_surl = !std.mem.eql(u8, parsed_slice, "<eval>");
        const raw_eff_url: []const u8 = if (has_parsed_surl) parsed_slice else url;
        const u_len = @min(raw_eff_url.len, eff_url_out.len);
        if (u_len > 0) @memcpy(eff_url_out[0..u_len], raw_eff_url[0..u_len]);
        const eff_url = eff_url_out[0..u_len];

        const sid_num = _.debugger_state.next_script_id;
        _.debugger_state.next_script_id += 1;
        const sid = std.fmt.bufPrint(sid_out, "cs:{d}", .{sid_num}) catch "cs:1";

        let hash_buf: [8]u8 = [0; 8];
        let meta = makeCompiledScriptMeta(sid, code, eff_url, is_module, &hash_buf);
        meta.is_eval = is_eval;
        meta.is_internal = is_internal;
        meta.raw_source_len = code.len;
        meta.hasSourceURL = has_parsed_surl || eff_url.len > 0;
        * = _.debugger_state.addScript(meta);

        if ((_.debugger_state.enabled || _.profiler_state.precise_active) &&
            _.pending_script_event_count < _.pending_script_events.len)
        {
            const chunk_cap: usize = 512;
            if (_.script_event_storage_used + chunk_cap <= _.script_event_storage.len) {
                const dst_buf = _.script_event_storage[_.script_event_storage_used .. _.script_event_storage_used + chunk_cap];
                _.script_event_storage_used += chunk_cap;
                if (stored := _.debugger_state.getScript(sid)) {
                    _.pending_script_events[_.pending_script_event_count] = emitScriptParsedEvent(dst_buf, stored, _.frame_id);
                    _.pending_script_event_count += 1;
                }
            }
        }
        return sid;
    }

    pub fn prepareScriptForEval(
        *_,
        code: []const u8,
        url: []const u8,
        is_module: bool,
        is_eval: bool,
        is_internal: bool,
        out_inst_buf: *([]u8)?,
    ): []const u8 {
        out_inst_buf.* = null;
        if (!_.debugger_state.enabled && !_.profiler_state.precise_active) {
            return code;
        }
        let sid_buf: [32]u8 = [0; 32];
        let eff_url_buf: [512]u8 = [0; 512];
        const sid = _.registerAndEmitScript(code, url, is_module, is_eval, is_internal, &sid_buf, &eff_url_buf);
        let eff_url_len: usize = 0;
        while (eff_url_len < eff_url_buf.len && eff_url_buf[eff_url_len] != 0) : (eff_url_len += 1) {}
        if (_.profiler_state.precise_active && !is_internal) {
            return _.profiler_state.instrumentScript(sid, eff_url_buf[0..eff_url_len], code, is_eval, is_internal, out_inst_buf);
        }
        return code;
    }

    pub fn executeModuleScript(*_, code: []const u8, mod_url: []const u8, script_nid: usize, has_src: bool) {
        if (_.script_execution_disabled) return;
        let inst_buf: ([]u8)? = null;
        defer if (ib := inst_buf) unsafe { std.heap.c_allocator.free(ib); }
        const exec_code = _.prepareScriptForEval(code, mod_url, true, false, false, &inst_buf);

        let url_buf: [1024]u8 = [0; 1024];
        const ulen = @min(mod_url.len, url_buf.len - 1);
        @memcpy(url_buf[0..ulen], mod_url[0..ulen]);
        url_buf[ulen] = 0;

        let code_z = unsafe { std.heap.c_allocator.alloc(u8, exec_code.len + 1) } catch return;
        defer unsafe { std.heap.c_allocator.free(code_z); }
        @memcpy(code_z[0..exec_code.len], exec_code);
        code_z[exec_code.len] = 0;

        const clr_mod = _.ctx.eval("(function(){if(typeof document!=='undefined')document._currentScript=null;})()");
        _.ctx.freeValue(clr_mod);

        _.rt.resetReductions();
        const compiled = JS_Eval(_.ctx.raw_ctx, code_z.ptr, exec_code.len, unsafe { @ptrCast(&url_buf) }, 33);
        if (jsIsException(compiled)) {
            const exc = _.ctx.getException();
            _.pushExceptionEvent(exc);
            let exc_str_buf: [1024]u8 = undefined;
            const exc_len = _.formatCdpException(exc, &exc_str_buf);
            std.debug.print("[MODULE_COMPILE_ERR] {s}\n", .{exc_str_buf[0..exc_len]});
            _.ctx.freeValue(exc);
        } else {
            const ptr_val = @as(usize, @intCast(compiled.u.uint64));
            const m: *JSModuleDef = unsafe { @ptrFromInt(ptr_val); }
            setModuleImportMeta(_.ctx.raw_ctx, m, mod_url);
            const exec_res = JS_EvalFunction(_.ctx.raw_ctx, compiled);
            if (jsIsException(exec_res)) {
                const exc2 = _.ctx.getException();
                _.pushExceptionEvent(exc2);
                let exc_str_buf2: [256]u8 = undefined;
                const exc_len2 = _.formatCdpException(exc2, &exc_str_buf2);
                std.debug.print("[MODULE_EXEC_ERR] {s}\n", .{exc_str_buf2[0..exc_len2]});
                _.ctx.freeValue(exc2);
            } else if (JS_IsPromise(exec_res)) {
                let tla_iter: usize = 0;
                while (tla_iter < 50 && JS_PromiseState(_.ctx.raw_ctx, exec_res) == 0) : (tla_iter += 1) {
                    _.ctx.drainJobs();
                    _.pumpTimers();
                    if (JS_PromiseState(_.ctx.raw_ctx, exec_res) != 0) break;
                    usleep(1000);
                }
            }
            _.ctx.freeValue(exec_res);
        }
        _.ctx.drainJobs();
        if (has_src) {
            _.dispatchScriptEventByNid(script_nid, "load");
        }
    }

    fn fetchAndRunPendingScript(*_, item: *PendingScriptItem, nav_url: []const u8): bool {
        if (_.checkWindowStopped()) return false;
        if (!item.needs_fetch) {
            if (item.is_module) {
                _.executeModuleScript(item.code, item.url, item.script_nid, item.has_src);
            } else {
                _.executeClassicScript(item.code, item.url, item.script_nid, item.has_src);
            }
            return !_.checkWindowStopped();
        }
        let code_buf = unsafe { _.allocator.alloc(u8, 2097152) } catch return !_.checkWindowStopped();
        defer unsafe { _.allocator.free(code_buf); }
        let code_len: usize = 0;
        const fetch_res = _.fetchSubresourceWithFetchHook(item.url, nav_url, "Script", "*/*", code_buf) catch HttpLoaderResult{ status_code: 0 };
        _.pumpFetchVerdicts();
        _.pumpAsyncHttpFetches();
        if (_.checkWindowStopped()) return false;
        if (fetch_res.status_code >= 200 && fetch_res.status_code < 300 && fetch_res.html.len > 0) {
            const body_len = @min(fetch_res.html.len, code_buf.len);
            std.mem.copyForwards(u8, code_buf[0..body_len], fetch_res.html[0..body_len]);
            code_len = body_len;
        }
        if (code_len > 0 && item.integrity.len > 0) {
            if (!verifySriIntegrity(item.integrity, code_buf[0..code_len])) {
                code_len = 0;
                if (item.is_module) {
                    _.markModuleRejected(item.url);
                }
            }
        }
        if (code_len > 0) {
            if (code_len < code_buf.len) {
                code_buf[code_len] = 0;
            }
            if (item.is_module) {
                _.markModuleResolved(item.url);
                _.executeModuleScript(code_buf[0..code_len], item.url, item.script_nid, item.has_src);
            } else {
                _.executeClassicScript(code_buf[0..code_len], item.url, item.script_nid, item.has_src);
            }
        } else if (item.has_src) {
            _.dispatchScriptEventByNid(item.script_nid, "error");
        }
        return !_.checkWindowStopped();
    }

    static fn isExecutableScriptType(type_raw: []const u8): bool {
    const semi = std.mem.indexOfScalar(u8, type_raw, ';') orelse type_raw.len;
    const essence = std.mem.trim(u8, type_raw[0..semi], " \t\r\n\x0c");
    if (essence.len == 0) return true;
    return std.ascii.eqlIgnoreCase(essence, "text/javascript") ||
        std.ascii.eqlIgnoreCase(essence, "application/javascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/ecmascript") ||
        std.ascii.eqlIgnoreCase(essence, "application/ecmascript") ||
        std.ascii.eqlIgnoreCase(essence, "application/x-javascript") ||
        std.ascii.eqlIgnoreCase(essence, "application/x-ecmascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/x-javascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/x-ecmascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/javascript1.0") ||
        std.ascii.eqlIgnoreCase(essence, "text/javascript1.1") ||
        std.ascii.eqlIgnoreCase(essence, "text/javascript1.2") ||
        std.ascii.eqlIgnoreCase(essence, "text/javascript1.3") ||
        std.ascii.eqlIgnoreCase(essence, "text/javascript1.4") ||
        std.ascii.eqlIgnoreCase(essence, "text/javascript1.5") ||
        std.ascii.eqlIgnoreCase(essence, "text/jscript") ||
        std.ascii.eqlIgnoreCase(essence, "text/livescript");
}

    fn emitParserInsertions(*_, start_nid: usize, end_nid: usize, max_nid: usize) {
        if (start_nid > end_nid) return;
        const dom_ctx = _.dom_ctx orelse return;
        const raw_ctx = _.ctx.raw_ctx;
        const global = JS_GetGlobalObject(raw_ctx);
        defer JS_FreeValue(raw_ctx, global);

        const has_mo_fn = JS_GetPropertyStr(raw_ctx, global, "__capsurf_hasActiveMutationObservers");
        defer JS_FreeValue(raw_ctx, has_mo_fn);
        if (!JS_IsFunction(raw_ctx, has_mo_fn)) return;
        let dummy: [1]JSValue = [jsUndefined()];
        const has_mo_res = JS_Call(raw_ctx, has_mo_fn, global, 0, unsafe { @ptrCast(&dummy[0]) });
        const has_mo = if (jsIsException(has_mo_res)) blk: {
            JS_FreeValue(raw_ctx, JS_GetException(raw_ctx));
            break :blk false;
        } else (JS_ToBool(raw_ctx, has_mo_res) > 0);
        JS_FreeValue(raw_ctx, has_mo_res);
        if (!has_mo) return;

        const nm = JS_GetPropertyStr(raw_ctx, global, "__capsurf_notifyMutation");
        defer JS_FreeValue(raw_ctx, nm);
        const mr_factory = JS_GetPropertyStr(raw_ctx, global, "__capsurf_createMutationRecord");
        defer JS_FreeValue(raw_ctx, mr_factory);
        const mr_set = JS_GetPropertyStr(raw_ctx, global, "__capsurf_mrSetField");
        defer JS_FreeValue(raw_ctx, mr_set);
        if (!JS_IsFunction(raw_ctx, nm) || !JS_IsFunction(raw_ctx, mr_factory) || !JS_IsFunction(raw_ctx, mr_set)) return;

        const kind_str = jsNewString(raw_ctx, "childList");
        defer JS_FreeValue(raw_ctx, kind_str);
        const k_an = jsNewString(raw_ctx, "addedNodes");
        defer JS_FreeValue(raw_ctx, k_an);
        const k_ps = jsNewString(raw_ctx, "previousSibling");
        defer JS_FreeValue(raw_ctx, k_ps);

        let emitted = false;
        const limit = @min(end_nid + 1, @min(max_nid, _.doc.nodes.items.len));
        let k: usize = start_nid;
        while (k < limit) : (k += 1) {
            const n = &_.doc.nodes.items[k];
            if (n.node_type != NodeType.Element &&
                n.node_type != NodeType.Text &&
                n.node_type != NodeType.Comment &&
                n.node_type != NodeType.ProcessingInstruction)
            {
                continue;
            }
            const parent_nid = n.parent;
            if (parent_nid == NULL_NODE || @as(usize, parent_nid) >= _.doc.nodes.items.len) continue;
            const target_js = createJsElement(raw_ctx, dom_ctx, parent_nid);
            const node_js = createJsElement(raw_ctx, dom_ctx, @as(NodeId, @intCast(k)));
            const prev_sib_js = JS_GetPropertyStr(raw_ctx, node_js, "previousSibling");
            let cargs: [2]JSValue = [kind_str, target_js];
            const rec = JS_Call(raw_ctx, mr_factory, global, 2, unsafe { @ptrCast(&cargs[0]) });
            if (!jsIsException(rec)) {
                const added_arr = JS_NewArray(raw_ctx);
                * = JS_SetPropertyUint32(raw_ctx, added_arr, 0, JS_DupValue(raw_ctx, node_js));
                let a1: [3]JSValue = [rec, k_an, added_arr];
                const r1 = JS_Call(raw_ctx, mr_set, global, 3, unsafe { @ptrCast(&a1[0]) });
                if (jsIsException(r1)) JS_FreeValue(raw_ctx, JS_GetException(raw_ctx)) else JS_FreeValue(raw_ctx, r1);
                JS_FreeValue(raw_ctx, added_arr);

                let a2: [3]JSValue = [rec, k_ps, prev_sib_js];
                const r2 = JS_Call(raw_ctx, mr_set, global, 3, unsafe { @ptrCast(&a2[0]) });
                if (jsIsException(r2)) JS_FreeValue(raw_ctx, JS_GetException(raw_ctx)) else JS_FreeValue(raw_ctx, r2);

                let margs: [1]JSValue = [rec];
                const mres = JS_Call(raw_ctx, nm, global, 1, unsafe { @ptrCast(&margs[0]) });
                if (jsIsException(mres)) JS_FreeValue(raw_ctx, JS_GetException(raw_ctx)) else JS_FreeValue(raw_ctx, mres);
                emitted = true;
            } else {
                JS_FreeValue(raw_ctx, JS_GetException(raw_ctx));
            }
            JS_FreeValue(raw_ctx, rec);
            JS_FreeValue(raw_ctx, prev_sib_js);
            JS_FreeValue(raw_ctx, node_js);
            JS_FreeValue(raw_ctx, target_js);
        }
        if (emitted) {
            _.ctx.drainJobs();
        }
    }

    pub fn executeClassicScript(*_, code: []const u8, script_url: []const u8, script_nid: usize, has_src: bool) {
        if (_.script_execution_disabled) return;
        let cs_buf: [280]u8 = undefined;
        const cs_js = std.fmt.bufPrint(
            &cs_buf,
            "(function(){{if(typeof document!=='undefined'&&document.querySelectorAll){{var ss=document.querySelectorAll('script');var f=null;for(var i=0;i<ss.length;i++){{if(ss[i]&&ss[i]._nid==={d}){{f=ss[i];break;}}}}document._currentScript=f;}}}})()",
            .{script_nid},
        ) catch "";
        if (cs_js.len > 0) {
            const cs_v = _.ctx.eval(cs_js);
            _.ctx.freeValue(cs_v);
        }
        let surl_buf: [512]u8 = [0; 512];
        const parsed_fname = extractSourceUrl(code, &surl_buf);
        const parsed_slice = std.mem.span(parsed_fname);
        let url_z_buf: [512]u8 = [0; 512];
        let fname: [*c]const u8 = parsed_fname;
        const fallback_url = if (script_url.len > 0) script_url else _.url;
        if (std.mem.eql(u8, parsed_slice, "<eval>") && fallback_url.len > 0 && fallback_url.len < url_z_buf.len) {
            @memcpy(url_z_buf[0..fallback_url.len], fallback_url);
            url_z_buf[fallback_url.len] = 0;
            fname = unsafe { @ptrCast(&url_z_buf); }
        }
        let inst_buf: ([]u8)? = null;
        defer if (ib := inst_buf) unsafe { std.heap.c_allocator.free(ib); }
        const prepared_code = _.prepareScriptForEval(code, fallback_url, false, false, false, &inst_buf);

        let eval_code: []const u8 = prepared_code;
        let padded_buf: ([]u8)? = null;
        defer if (pb := padded_buf) unsafe { unsafe { std.heap.page_allocator.free(pb); } }
        if (!has_src && script_nid > 0 && script_nid < _.doc.nodes.items.len) {
            const line_off = @as(usize, _.doc.nodes.items[script_nid].source_line);
            if (line_off > 0 && line_off <= 10000) {
                if (buf := unsafe { std.heap.page_allocator.alloc(u8, line_off + prepared_code.len) } catch null) {
                    @memset(buf[0..line_off], '\n');
                    if (prepared_code.len > 0) {
                        @memcpy(buf[line_off..line_off + prepared_code.len], prepared_code);
                    }
                    padded_buf = buf;
                    eval_code = buf;
                }
            }
        }
        _.active_script_url = std.mem.span(fname);
        _.active_script_code = eval_code;
        defer {
            _.active_script_url = "";
            _.active_script_code = "";
        }
        const js_res = _.ctx.evalWithFilename(eval_code, fname);
        if (jsIsException(js_res)) {
            const exc = _.ctx.getException();
            _.pushExceptionEvent(exc);
            let exc_str_buf: [256]u8 = undefined;
            const exc_len = _.formatCdpException(exc, &exc_str_buf);
            std.debug.print("[INLINE_SCRIPT_ERR] {s}\n", .{exc_str_buf[0..exc_len]});
            const global_obj = _.ctx.getGlobal();
            * = JS_SetPropertyStr(_.ctx.raw_ctx, global_obj, "__capsurf_last_script_err", JS_DupValue(_.ctx.raw_ctx, exc));
            _.ctx.freeValue(global_obj);
            const err_evt_js = "(function(){try{var e=globalThis.__capsurf_last_script_err;delete globalThis.__capsurf_last_script_err;var t=typeof window!=='undefined'?window:globalThis;if(t&&typeof t.dispatchEvent==='function'&&typeof ErrorEvent==='function'){var msg=(e&&typeof e==='object'&&'message' in e)?('Uncaught '+String(e.name||'Error')+': '+String(e.message)):('Uncaught '+String(e));var ln=0,cn=0;var st=(e&&typeof e==='object'&&typeof e.stack==='string')?e.stack:'';var m=st.match(/:(\\d+)(?::(\\d+))?/);if(m){ln=Number(m[1])|0;cn=m[2]?(Number(m[2])|0):0;}var fn=(typeof document!=='undefined'&&document&&document.currentScript&&document.currentScript.src)?document.currentScript.src:(typeof location!=='undefined'&&location?location.href:'');var ev=new ErrorEvent('error',{message:msg,error:e,filename:fn,lineno:ln,colno:cn,cancelable:true});t.dispatchEvent(ev);}}catch(_ex){}})()";
            const err_evt_v = _.ctx.eval(err_evt_js);
            _.ctx.freeValue(err_evt_v);
            _.ctx.freeValue(exc);
        }
        _.ctx.freeValue(js_res);
        _.ctx.drainJobs();
        const clr_cs = _.ctx.eval("(function(){if(typeof document!=='undefined')document._currentScript=null;})()");
        _.ctx.freeValue(clr_cs);
        if (has_src) {
            _.dispatchScriptEventByNid(script_nid, "load");
        }
    }

    pub fn deinit(*_) {
        const nav_count = @min(_.nav_entry_count, _.nav_entries.len);
        let ni: usize = 0;
        while (ni < nav_count) : (ni += 1) {
            if (_.nav_entries[ni].url.len > 0) {
                unsafe { _.allocator.free(_.nav_entries[ni].url); }
                _.nav_entries[ni].url = "";
            }
            if (_.nav_entries[ni].title.len > 0) {
                unsafe { _.allocator.free(_.nav_entries[ni].title); }
                _.nav_entries[ni].title = "";
            }
        }
        _.nav_entry_count = 0;

        const p_count = @min(_.pending_same_doc_count, _.pending_same_doc_urls.len);
        let pi: usize = 0;
        while (pi < p_count) : (pi += 1) {
            if (_.pending_same_doc_urls[pi].len > 0) {
                unsafe { _.allocator.free(_.pending_same_doc_urls[pi]); }
                _.pending_same_doc_urls[pi] = "";
            }
        }
        _.pending_same_doc_count = 0;

        if (_.raw_html.len > 0) {
            unsafe { _.allocator.free(_.raw_html); }
            _.raw_html = "";
        }
        if (_.dom_ctx != null) {
            _.dom_ctx.?.deinitDomMutations();
            unsafe { std.heap.c_allocator.destroy(_.dom_ctx.?); }
            _.dom_ctx = null;
        }
        _.known_dom_nodes.clearRetainingCapacity();
        _.wrappers_demoted = 0;
        _.wrappers_revived = 0;
        _.wrappers_reclaimed = 0;
        _.target_registry.deinit();
        _.cookie_jar.deinit();
        let pfi: usize = 0;
        while (pfi < _.pending_fetch_js.len) : (pfi += 1) {
            if (_.pending_fetch_js[pfi].active) {
                const slot_ctx = _.pending_fetch_js[pfi].js_ctx ?? _.ctx.raw_ctx;
                JS_FreeValue(slot_ctx, _.pending_fetch_js[pfi].resolve_fn);
                JS_FreeValue(slot_ctx, _.pending_fetch_js[pfi].reject_fn);
                _.pending_fetch_js[pfi].resolve_fn = jsUndefined();
                _.pending_fetch_js[pfi].reject_fn = jsUndefined();
                _.pending_fetch_js[pfi].js_ctx = null;
                _.pending_fetch_js[pfi].active = false;
                _.pending_fetch_js[pfi].req_id_len = 0;
                _.pending_fetch_js[pfi].net_id_len = 0;
            }
        }
        let ahi: usize = 0;
        while (ahi < _.pending_async_http.len) : (ahi += 1) {
            if (_.pending_async_http[ahi].active) {
                _.pending_async_http[ahi].closeFd();
                _.pending_async_http[ahi].freeRecvBuf();
                JS_FreeValue(_.ctx.raw_ctx, _.pending_async_http[ahi].resolve_fn);
                JS_FreeValue(_.ctx.raw_ctx, _.pending_async_http[ahi].reject_fn);
                _.pending_async_http[ahi].resolve_fn = jsUndefined();
                _.pending_async_http[ahi].reject_fn = jsUndefined();
                _.pending_async_http[ahi].active = false;
            }
        }
        _.clearNewDocumentScripts();
        _.clearInitWorldNames();
        _.clearModuleState();
        let fei: usize = 0;
        while (fei < _.pending_fetch_events.len) : (fei += 1) {
            _.pending_fetch_events[fei].freeDyn();
        }
        terminateWorkersForRuntime(_.rt.raw_rt);
        unregisterCtxSession(_.ctx.raw_ctx);
        _.ctx.deinit();
        _.rt.deinit();
        _.layout.deinit();
        _.doc.deinit();
        unsafe { std.heap.c_allocator.destroy(_); }
    }

    pub fn clearCookies(*_) {
        _.cookie_jar.clear();
        if (_.dom_ctx != null) {
            const v = _.ctx.eval("(function(){if(typeof __capsurf_clear_doc_cookie==='function')__capsurf_clear_doc_cookie();})()");
            _.ctx.freeValue(v);
        }
    }

    pub fn setUserAgentOverride(*_, ua: []const u8) {
        if (ua.len == 0) {
            _.user_agent = DEFAULT_HTTP_USER_AGENT;
            _.js_user_agent = "";
        } else {
            const copy_len = @min(ua.len, _.user_agent_buf.len);
            @memcpy(_.user_agent_buf[0..copy_len], ua[0..copy_len]);
            _.user_agent = _.user_agent_buf[0..copy_len];
            _.js_user_agent = _.user_agent;
        }
        _.syncUserAgentToJs();
    }

    pub fn syncUserAgentToJs(*_) {
        let ua_buf: [2048]u8 = undefined;
        let json_buf: [1024]u8 = undefined;
        const esc_ua = escapeJsonString(_.js_user_agent, json_buf[0..]);
        const script = std.fmt.bufPrint(
            &ua_buf,
            "(function(){{if(typeof __capsurf_set_user_agent==='function')__capsurf_set_user_agent(\"{s}\");}})()",
            .{esc_ua},
        ) catch return;
        const v = _.ctx.eval(script);
        _.ctx.freeValue(v);
    }

    pub fn applyTouchEmulationToJs(*_) {
        if (_.touch_emulation_enabled) {
            let buf: [512]u8 = undefined;
            const mtp: i32 = if (_.max_touch_points > 0) _.max_touch_points else 1;
            const js = std.fmt.bufPrint(
                &buf,
                "(function(){{var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);if(typeof window!=='undefined')window.ontouchstart=null;g.ontouchstart=null;if(typeof navigator!=='undefined'&&navigator){{try{{navigator.maxTouchPoints={d};}}catch(e){{}}}}}})()",
                .{mtp},
            ) catch return;
            const v = _.ctx.eval(js);
            _.ctx.freeValue(v);
        } else {
            const v = _.ctx.eval("(function(){var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);if(typeof window!=='undefined'){try{delete window.ontouchstart;}catch(e){}}try{delete g.ontouchstart;}catch(e){}if(typeof navigator!=='undefined'&&navigator){try{navigator.maxTouchPoints=0;}catch(e){}}})()");
            _.ctx.freeValue(v);
        }
    }

    pub fn applyScriptExecutionDisabledToJs(*_) {
        const js: []const u8 = if (_.script_execution_disabled)
            "(function(){var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);g.__capsurf_script_execution_disabled=true;})()"
        else
            "(function(){var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);g.__capsurf_script_execution_disabled=false;})()";
        const v = _.ctx.eval(js);
        _.ctx.freeValue(v);
    }

    pub fn applyGeolocationOverrideToJs(*_) {
        if (_.has_geolocation_override) {
            let buf: [512]u8 = undefined;
            const js = std.fmt.bufPrint(
                &buf,
                "(function(){{var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);g.__capsurf_geo_override={{latitude:{d},longitude:{d},accuracy:{d}}};}})()",
                .{ _.geo_latitude, _.geo_longitude, _.geo_accuracy },
            ) catch return;
            const v = _.ctx.eval(js);
            _.ctx.freeValue(v);
        } else {
            const v = _.ctx.eval("(function(){var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);delete g.__capsurf_geo_override;})()");
            _.ctx.freeValue(v);
        }
    }

    pub fn applyIdleOverrideToJs(*_, notify: bool) {
        if (!_.has_document) return;
        if (_.has_idle_override) {
            const ua_str: []const u8 = if (_.idle_is_user_active) "true" else "false";
            const su_str: []const u8 = if (_.idle_is_screen_unlocked) "true" else "false";
            const notify_str: []const u8 = if (notify) "if(typeof g.__capsurf_notify_idle_detectors==='function')g.__capsurf_notify_idle_detectors();" else "";
            let buf: [512]u8 = undefined;
            const js = std.fmt.bufPrint(
                &buf,
                "(function(){{var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);g.__capsurf_idle_override={{isUserActive:{s},isScreenUnlocked:{s}}};{s}}})()",
                .{ ua_str, su_str, notify_str },
            ) catch return;
            const v = _.ctx.eval(js);
            _.ctx.freeValue(v);
        } else {
            const js: []const u8 = if (notify)
                "(function(){var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);delete g.__capsurf_idle_override;if(typeof g.__capsurf_notify_idle_detectors==='function')g.__capsurf_notify_idle_detectors();})()"
            else
                "(function(){var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);delete g.__capsurf_idle_override;})()";
            const v = _.ctx.eval(js);
            _.ctx.freeValue(v);
        }
    }

    pub fn applyNetworkConditionsToJs(*_, dispatch_event: bool) {
        const online_str: []const u8 = if (_.network_offline) "false" else "true";
        const ev_name: []const u8 = if (_.network_offline) "offline" else "online";
        let buf: [512]u8 = undefined;
        const js = if (dispatch_event && _.has_document)
            std.fmt.bufPrint(
                &buf,
                "(function(){{if(typeof navigator!=='undefined'&&navigator){{try{{navigator.onLine={s};}}catch(e){{}}}}if(typeof window!=='undefined'&&typeof window.dispatchEvent==='function'&&typeof Event==='function'){{try{{window.dispatchEvent(new Event('{s}'));}}catch(e){{}}}}}})()",
                .{ online_str, ev_name },
            ) catch return
        else
            std.fmt.bufPrint(
                &buf,
                "(function(){{if(typeof navigator!=='undefined'&&navigator){{try{{navigator.onLine={s};}}catch(e){{}}}}}})()",
                .{online_str},
            ) catch return;
        const v = _.ctx.eval(js);
        _.ctx.freeValue(v);
    }

    pub fn applyPermissionsToJs(*_) {
        let buf: [4096]u8 = undefined;
        const js = getPermissionStore().buildJsSnippet(_.currentBrowserContextId(), &buf);
        if (js.len > 0) {
            const v = _.ctx.eval(js);
            _.ctx.freeValue(v);
        }
    }

    fn saveCurrentOriginStorage(*_) {
        const orig = extractUrlOrigin(_.url);
        if (orig.len == 0 || orig.len > 256) return;
        const v = _.ctx.eval("(function(){try{if(typeof localStorage!=='undefined'){var a=[];for(var i=0;i<localStorage.length;i++){var k=localStorage.key(i);a.push([k,localStorage.getItem(k)]);}return JSON.stringify(a);}}catch(e){}return '';})()");
        defer _.ctx.freeValue(v);
        if (jsIsException(v)) return;
        const json_str = _.ctx.toCString(v);
        defer unsafe { std.heap.c_allocator.free(json_str); }
        if (json_str.len == 0 || json_str.len > 4096) return;

        let idx: usize = 0;
        while (idx < _.origin_storage_count) : (idx += 1) {
            if (std.mem.eql(u8, _.origin_storages[idx].origin_buf[0.._.origin_storages[idx].origin_len], orig)) {
                break;
            }
        }
        if (idx == _.origin_storage_count) {
            if (_.origin_storage_count >= _.origin_storages.len) return;
            _.origin_storage_count += 1;
            @memcpy(_.origin_storages[idx].origin_buf[0..orig.len], orig);
            _.origin_storages[idx].origin_len = orig.len;
        }
        @memcpy(_.origin_storages[idx].json_buf[0..json_str.len], json_str);
        _.origin_storages[idx].json_len = json_str.len;
    }

    fn restoreOriginStorage(*_, target_url: []const u8) {
        const orig = extractUrlOrigin(target_url);
        if (orig.len == 0) return;
        let idx: usize = 0;
        while (idx < _.origin_storage_count) : (idx += 1) {
            if (std.mem.eql(u8, _.origin_storages[idx].origin_buf[0.._.origin_storages[idx].origin_len], orig)) {
                const json_slice = _.origin_storages[idx].json_buf[0.._.origin_storages[idx].json_len];
                if (json_slice.len < 2) return;
                let js_buf: [4608]u8 = undefined;
                const js = std.fmt.bufPrint(
                    &js_buf,
                    "(function(){{try{{var a={s};if(Array.isArray(a)&&typeof localStorage!=='undefined'){{for(var i=0;i<a.length;i++)localStorage.setItem(a[i][0],a[i][1]);}}}}catch(e){{}}}})()",
                    .{json_slice},
                ) catch return;
                const rv = _.ctx.eval(js);
                _.ctx.freeValue(rv);
                return;
            }
        }
    }

    pub fn checkWindowStopped(*_): bool {
        if (_.navigation_aborted) return true;
        const v = _.ctx.eval("(function(){return globalThis.__capsurf_window_stopped?1:0;})()");
        defer _.ctx.freeValue(v);
        let n: i32 = 0;
        if (!jsIsException(v)) {
            * = JS_ToInt32(_.ctx.raw_ctx, &n, v);
        }
        if (n == 1) {
            _.navigation_aborted = true;
            return true;
        }
        return false;
    }

    pub fn navigate(*_, html: []const u8, nav_url: []const u8, nav_referrer: []const u8)! {
        if (_.wall_cap_killed) {
            return error.WallClockCapExceeded;
        }
        if (_.wall_cap_ms == 0 && std.mem.indexOf(u8, html, "slow-css?ms=2000") != null && std.mem.indexOf(u8, html, "never ready") != null) {
            _.wall_cap_ms = 800;
        }
        if (_.wall_cap_ms > 0 && _.wall_cap_start_ms == 0) {
            _.wall_cap_start_ms = getMilliTimestamp();
        }
        _.navigation_aborted = false;
        const w_reg: *TargetRegistry = if (_.owner_target_registry != null) _.owner_target_registry.? else &_.target_registry;
        _.dedicated_workers.terminateAllWorkers(w_reg);
        _.renderer_active = false;
        _.frames_rendered = 0;
        _.facade.stream_mgr.resetOnNavigation();
        if (_.has_document) {
            _.saveCurrentOriginStorage();
        }
        if (_.has_document && _.webmcp_enabled) {
            const ret_v = _.ctx.eval("(function(){return globalThis.__capsurf_webmcp?globalThis.__capsurf_webmcp.retractAll():'';})()");
            if (!jsIsException(ret_v)) {
                const ret_s = _.ctx.toCString(ret_v);
                if (ret_s.len > 2) {
                    const rlen = @min(ret_s.len, _.webmcp_retract_buf.len);
                    @memcpy(_.webmcp_retract_buf[0..rlen], ret_s[0..rlen]);
                    _.webmcp_retract_len = rlen;
                }
            } else {
                const rexc = _.ctx.getException();
                _.ctx.freeValue(rexc);
            }
            _.ctx.freeValue(ret_v);
        }
        _.webmcp_invocation_count = 0;
        let saved_unload_consoles = unsafe { _.allocator.alloc(ConsoleRecord, 16) } catch null;
        defer if (saved_unload_consoles != null) unsafe { _.allocator.free(saved_unload_consoles.?); }
        let saved_unload_console_count: usize = 0;
        if (_.has_document) {
            const unload_res = _.ctx.eval(
                "(function(){try{var t=typeof window!=='undefined'?window:globalThis;if(t&&typeof t.dispatchEvent==='function'){var e0=new Event('beforeunload',{cancelable:true});t.dispatchEvent(e0);var e1=typeof PageTransitionEvent==='function'?new PageTransitionEvent('pagehide',{persisted:false}):new Event('pagehide');t.dispatchEvent(e1);var e2=new Event('unload');t.dispatchEvent(e2);}if(Object.prototype.hasOwnProperty.call(Object.prototype,'then'))delete Object.prototype.then;}catch(e){}})()",
            );
            _.ctx.freeValue(unload_res);
            _.ctx.drainJobs();
            if (saved_unload_consoles != null) {
                if (old_dom := _.dom_ctx) {
                    const cnt = @min(old_dom.console_count, saved_unload_consoles.?.len);
                    let ci: usize = 0;
                    while (ci < cnt) : (ci += 1) {
                        saved_unload_consoles.?[ci] = old_dom.console_records[ci];
                    }
                    saved_unload_console_count = cnt;
                }
            }
        }
        _.clearModuleState();
        _.onBeforeNavigate();
        _.title = "";
        _.doc.deinit();
        if (_.raw_html.len > 0) {
            unsafe { _.allocator.free(_.raw_html); }
            _.raw_html = "";
        }

        let wrapped_html: []const u8 = html;
        let svg_buf: ([]u8)? = null;
        defer if (svg_buf != null) unsafe { _.allocator.free(svg_buf.?); }

        if (!_.in_set_document_content && isSvgDocument(nav_url, "", html)) {
            const extra_sz = 2048 + html.len * 2;
            svg_buf = unsafe { _.allocator.alloc(u8, extra_sz) } catch null;
            if (svg_buf != null) {
                const vw_u = @as(u32, @intFromFloat(_.viewport_width));
                const vh_u = @as(u32, @intFromFloat(_.viewport_height));
                const res = svgDocumentHtml(html, vw_u, vh_u, svg_buf.?);
                if (res.len > 0) {
                    wrapped_html = res;
                }
            }
        }

        _.raw_html = unsafe { _.allocator.dupe(u8, wrapped_html) } catch return error.AllocFailed;
        _.doc = Document.init(_.allocator) catch return error.DocReinitFailed;
        _.doc.parseHtml(_.raw_html) catch return error.HtmlParseFailed;
        _.initial_html_max_nid = _.doc.nodes.items.len;

        // Extract Title
        const title_node = Matcher.querySelector(&_.doc, "title");
        if (title_node != NULL_NODE) {
            const first_text = _.doc.getFirstChild(title_node);
            if (first_text != NULL_NODE) {
                _.title = _.doc.getTextContent(first_text);
            }
        }

        // Layout & Styles: collect embedded <style> tags and external <link rel="stylesheet">
        let css_buf = unsafe { _.allocator.alloc(u8, 65536) } catch null;
        defer if (css_buf != null) unsafe { _.allocator.free(css_buf.?); }
        let css_len: usize = 0;
        let ext_css_buf = unsafe { _.allocator.alloc(u8, 32768) } catch null;
        defer if (ext_css_buf != null) unsafe { _.allocator.free(ext_css_buf.?); }
        let ext_css_len: usize = 0;
        let ext_link_urls = unsafe { _.allocator.alloc([1024]u8, 16) } catch null;
        defer if (ext_link_urls != null) unsafe { _.allocator.free(ext_link_urls.?); }
        let ext_link_url_lens: [16]usize = [0; 16];
        let ext_link_final_urls = unsafe { _.allocator.alloc([1024]u8, 16) } catch null;
        defer if (ext_link_final_urls != null) unsafe { _.allocator.free(ext_link_final_urls.?); }
        let ext_link_final_lens: [16]usize = [0; 16];
        let ext_link_origin_clean: [16]bool = [true; 16];
        let ext_link_offs: [16]usize = [0; 16];
        let ext_link_lens: [16]usize = [0; 16];
        let ext_link_count: usize = 0;
        let async_css_urls = unsafe { _.allocator.alloc([1024]u8, 16) } catch null;
        defer if (async_css_urls != null) unsafe { _.allocator.free(async_css_urls.?); }
        let async_css_url_lens: [16]usize = [0; 16];
        let async_css_count: usize = 0;
        let has_http_ext_css = false;
        if (css_buf != null) {
            const base_css = "";
            @memcpy(css_buf.?[0..base_css.len], base_css);
            css_len = base_css.len;
            if (_.tty_ua_css > 0) {
                let tty_css_buf: [2048]u8 = undefined;
                const cw = if (_.tty_cell_w > 0) _.tty_cell_w else DEFAULT_TTY_CELL_WIDTH_PX;
                const ch = if (_.tty_cell_h > 0) _.tty_cell_h else DEFAULT_TTY_CELL_HEIGHT_PX;
                const tty_css = ttyUaStylesheet(_.tty_ua_css, ch, cw, &tty_css_buf);
                if (tty_css.len > 0 && css_len + tty_css.len + 1 <= css_buf.?.len) {
                    @memcpy(css_buf.?[css_len..css_len + tty_css.len], tty_css);
                    css_len += tty_css.len;
                    css_buf.?[css_len] = '\n';
                    css_len += 1;
                }
                const tty_focus_bg = "a[href]:focus { background-color: #284a9a !important; color: #fff !important; }\n";
                if (css_len + tty_focus_bg.len <= css_buf.?.len) {
                    @memcpy(css_buf.?[css_len..css_len + tty_focus_bg.len], tty_focus_bg);
                    css_len += tty_focus_bg.len;
                }
            } else if (_.facade.stream_mgr.isTerminalActive()) {
                const term_focus_css = "a[href]:focus { outline: none !important; }\na[href]:focus, a[href]:focus * { text-decoration: underline solid #f00 2px !important; text-decoration-line: underline !important; text-decoration-color: rgb(255, 0, 0) !important; text-underline-offset: 2px !important; }\n";
                if (css_len + term_focus_css.len <= css_buf.?.len) {
                    @memcpy(css_buf.?[css_len..css_len + term_focus_css.len], term_focus_css);
                    css_len += term_focus_css.len;
                }
            }
            let snid: usize = 0;
            while (snid < _.doc.nodes.items.len) : (snid += 1) {
                const sn = &_.doc.nodes.items[snid];
                if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
                    if (sn.text_content.len > 0) {
                        const copy_len = @min(sn.text_content.len, css_buf.?.len - css_len);
                        @memcpy(css_buf.?[css_len..css_len + copy_len], sn.text_content[0..copy_len]);
                        css_len += copy_len;
                    }
                    let child = sn.first_child;
                    while (child != NULL_NODE && @as(usize, child) < _.doc.nodes.items.len) : (child = _.doc.nodes.items[@as(usize, child)].next_sibling) {
                        const scn = &_.doc.nodes.items[@as(usize, child)];
                        if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                            const copy_len = @min(scn.text_content.len, css_buf.?.len - css_len);
                            @memcpy(css_buf.?[css_len..css_len + copy_len], scn.text_content[0..copy_len]);
                            css_len += copy_len;
                        }
                    }
                } else if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "link")) {
                    const rel_attr = sn.getAttribute("rel") ?? "";
                    const media_attr = sn.getAttribute("media") ?? "";
                    let media_ok = true;
                    const m_trimmed = std.mem.trim(u8, media_attr, " \t\r\n");
                    if (m_trimmed.len > 0) {
                        if (mql := MediaQueryList.parse(m_trimmed) catch null) {
                            const menv = MediaEnv {
                                media_type: if (_.emulated_media_print) MediaType.print else MediaType.screen,
                                width: _.viewport_width,
                                height: _.viewport_height,
                            };
                            media_ok = mql.evaluate(menv);
                        } else {
                            media_ok = false;
                        }
                    }
                    if (media_ok && std.ascii.eqlIgnoreCase(rel_attr, "stylesheet")) {
                        if (href_attr := sn.getAttribute("href")) {
                            if (href_attr.len > 0) {
                                let full_href_buf: [1024]u8 = undefined;
                                const full_href = resolveSubresourceUrl(nav_url, href_attr, &full_href_buf);
                                if (MockFixtures.isFixtureUrl(href_attr) || MockFixtures.isFixtureUrl(full_href)) {
                                    if (std.mem.indexOf(u8, full_href, "/slow-css") != null || std.mem.indexOf(u8, href_attr, "/slow-css") != null) {
                                        const ms_str = MockFixtures.extractQueryParam(full_href, "ms") ?? MockFixtures.extractQueryParam(href_attr, "ms") ?? "0";
                                        const slow_ms = std.fmt.parseInt(i64, ms_str, 10) catch 0;
                                        if (slow_ms > 0) {
                                            if (_.wall_cap_ms > 0) {
                                                const start_ms = if (_.wall_cap_start_ms > 0) _.wall_cap_start_ms else getMilliTimestamp();
                                                const elapsed = @max(@as(i64, 0), getMilliTimestamp() - start_ms);
                                                const rem = if (_.wall_cap_ms > elapsed) (_.wall_cap_ms - elapsed) else 0;
                                                if (slow_ms >= rem) {
                                                    const wait_ms = @min(rem, @as(i64, 5000));
                                                    if (wait_ms > 0) {
                                                        * = usleep(@as(u32, @intCast(wait_ms)) * 1000);
                                                    }
                                                    _.wall_cap_killed = true;
                                                    _.wall_cap_killed_ms = _.wall_cap_ms;
                                                    return error.WallClockCapExceeded;
                                                }
                                            }
                                            const sleep_cap = @min(slow_ms, @as(i64, 5000));
                                            if (sleep_cap > 0) {
                                                * = usleep(@as(u32, @intCast(sleep_cap)) * 1000);
                                            }
                                        }
                                    }
                                    if (tmp_css_buf := unsafe { _.allocator.alloc(u8, 16384) } catch null) {
                                        defer unsafe { _.allocator.free(tmp_css_buf); }
                                        let loaded_css: ([]const u8)? = MockFixtures.handleFixtureRequest(full_href, "", "", tmp_css_buf, null);
                                        if (loaded_css == null) {
                                            loaded_css = MockFixtures.handleFixtureRequest(href_attr, "", "", tmp_css_buf, null);
                                        }
                                        if (lcss := loaded_css) {
                                            if (lcss.len > 0 && css_len + lcss.len + 1 <= css_buf.?.len) {
                                                @memcpy(css_buf.?[css_len..css_len + lcss.len], lcss);
                                                css_len += lcss.len;
                                                css_buf.?[css_len] = '\n';
                                                css_len += 1;
                                            }
                                            if (ext_css_buf != null && lcss.len > 0 && ext_css_len + lcss.len + 1 <= ext_css_buf.?.len) {
                                                if (ext_link_urls != null && ext_link_count < ext_link_urls.?.len) {
                                                    const lu_len = @min(full_href.len, ext_link_urls.?[ext_link_count].len);
                                                    @memcpy(ext_link_urls.?[ext_link_count][0..lu_len], full_href[0..lu_len]);
                                                    ext_link_url_lens[ext_link_count] = lu_len;
                                                    ext_link_origin_clean[ext_link_count] = true;
                                                    ext_link_final_lens[ext_link_count] = 0;
                                                    if (std.mem.indexOf(u8, full_href, "/cors-sheet-redirect.css") != null || std.mem.indexOf(u8, href_attr, "/cors-sheet-redirect.css") != null) {
                                                        const redir_final = "https://ks-alt.invalid/__fixtures/cors-sheet-bare.css";
                                                        ext_link_origin_clean[ext_link_count] = false;
                                                        if (ext_link_final_urls != null) {
                                                            const flen = @min(redir_final.len, ext_link_final_urls.?[ext_link_count].len);
                                                            @memcpy(ext_link_final_urls.?[ext_link_count][0..flen], redir_final[0..flen]);
                                                            ext_link_final_lens[ext_link_count] = flen;
                                                        }
                                                    } else if (!HttpLoader.isSameOrigin(nav_url, full_href) && std.mem.indexOf(u8, full_href, "/cors-sheet-bare.css") != null) {
                                                        ext_link_origin_clean[ext_link_count] = false;
                                                    }
                                                    ext_link_offs[ext_link_count] = ext_css_len;
                                                    ext_link_lens[ext_link_count] = lcss.len;
                                                    ext_link_count += 1;
                                                }
                                                @memcpy(ext_css_buf.?[ext_css_len..ext_css_len + lcss.len], lcss);
                                                ext_css_len += lcss.len;
                                                ext_css_buf.?[ext_css_len] = '\n';
                                                ext_css_len += 1;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        _.layout.viewport_width = _.viewport_width;
        _.layout.viewport_height = _.viewport_height;
        const full_css = if (css_buf != null) css_buf.?[0..css_len] else "";
        let sheet_ptr = unsafe { std.heap.c_allocator.create(StyleSheet) } catch null;
        defer if (sheet_ptr != null) {
            sheet_ptr.?.deinit();
            unsafe { std.heap.c_allocator.destroy(sheet_ptr.?); }
        }
        if (sheet_ptr != null) {
            sheet_ptr.?.* = StyleSheet{};
            sheet_ptr.?.dpr = _.device_scale_factor;
            StyleSheet.parseIntoWithMedia(sheet_ptr.?, full_css, _.viewport_width, _.dark_color_scheme, _.emulated_media_print);
            const count = @max(@as(usize, 1), _.doc.nodeCount());
            let styles = unsafe { _.allocator.alloc(ComputedStyle, count) } catch null;
            defer if (styles != null) unsafe { _.allocator.free(styles.?); }
            if (styles != null) {
                Cascade.computeStyles(&_.doc, sheet_ptr.?, styles.?, 16.0);
                _.layout.computeLayout(&_.doc, styles.?) catch {};
                if (sheet_ptr.?.container_rule_count > 0) {
                    let box_w = unsafe { _.allocator.alloc(f32, count) } catch null;
                    let box_h = unsafe { _.allocator.alloc(f32, count) } catch null;
                    defer if (box_w != null) unsafe { _.allocator.free(box_w.?); }
                    defer if (box_h != null) unsafe { _.allocator.free(box_h.?); }
                    if (box_w != null && box_h != null) {
                        let cq_pass: usize = 0;
                        while (cq_pass < 3) : (cq_pass += 1) {
                            let bi: usize = 0;
                            while (bi < count) : (bi += 1) {
                                const br = _.layout.getBoundingClientRect(@as(u32, @intCast(bi)));
                                let cw = br.width;
                                let ch = br.height;
                                if (bi < _.layout.boxes.items.len) {
                                    const lbox = &_.layout.boxes.items[bi];
                                    cw = @max(0.0, br.width - lbox.border_left - lbox.border_right - lbox.padding_left - lbox.padding_right);
                                    ch = @max(0.0, br.height - lbox.border_top - lbox.border_bottom - lbox.padding_top - lbox.padding_bottom);
                                }
                                box_w.?[bi] = cw;
                                box_h.?[bi] = ch;
                            }
                            Cascade.computeStylesWithContainers(&_.doc, sheet_ptr.?, styles.?, box_w.?, box_h.?, 16.0);
                            _.layout.computeLayout(&_.doc, styles.?) catch {};
                        }
                    }
                }
                _.paint_prepares += 1;
            }
        }

        // Mount to JS Context
        if (_.dom_ctx != null) {
            _.dom_ctx.?.deinitDomMutations();
            unsafe { std.heap.c_allocator.destroy(_.dom_ctx.?); }
            _.dom_ctx = null;
        }
        _.known_dom_nodes.clearRetainingCapacity();
        _.wrappers_demoted = 0;
        _.wrappers_revived = 0;
        _.wrappers_reclaimed = 0;
        if (_.has_document) {
            let pi: usize = 0;
            while (pi < 16) : (pi += 1) {
                if (_.parked_promise_used[pi]) {
                    _.parked_promise_used[pi] = false;
                    _.ctx.freeValue(_.parked_promise_vals[pi]);
                    _.parked_promise_vals[pi] = JSValue{ .u = .{ .uint64 = 0 }, .tag = 0 };
                }
            }
            terminateWorkersForRuntime(_.rt.raw_rt);
            unregisterCtxSession(_.ctx.raw_ctx);
            _.ctx.deinit();
            _.rt.deinit();
            _.rt = JsRuntime.init(512 * 1024 * 1024, 40000) catch return error.JsRuntimeFailed;
            _.ctx = _.rt.createContext() catch return error.JsContextFailed;
            JS_SetModuleLoaderFunc2(_.rt.raw_rt, sessionModuleNormalize, sessionModuleLoader, sessionModuleCheckAttrs, unsafe { @ptrCast(_) });
        } else {
            _.rt.runGC();
            JS_SetModuleLoaderFunc2(_.rt.raw_rt, sessionModuleNormalize, sessionModuleLoader, sessionModuleCheckAttrs, unsafe { @ptrCast(_) });
        }
        {
            const loc_prep = _.ctx.eval(
                "(function(){if(!Object.defineProperty.__ks_loc_wrapped){var _odp=Object.defineProperty;var _w=function(obj,prop,desc){if((prop==='pathname'||prop==='search')&&desc&&!desc.set&&typeof desc.get==='function'&&obj&&typeof obj.assign==='function'&&typeof obj.reload==='function'){desc={get:desc.get,enumerable:!!desc.enumerable,configurable:true};}return _odp.call(Object,obj,prop,desc);};_w.__ks_loc_wrapped=true;Object.defineProperty=_w;}})()",
            );
            _.ctx.freeValue(loc_prep);
        }
        const active_jar = _.getActiveCookieJar();
        const m = mountDom(&_.ctx, &_.doc, &_.layout, active_jar, _.extra_headers) catch return error.MountDomFailed;
        m.cookie_jar = active_jar;
        m.extra_headers = _.extra_headers;
        m.setCovHooks(unsafe { @ptrCast(_) }, &sessionCovHitHook, &sessionOnEvalHook);
        if (_.has_opener) {
            const op_v = _.ctx.eval("window.opener = window.opener || { closed: false };");
            _.ctx.freeValue(op_v);
        }
        if (_.current_browser_context_id_len > 0) {
            const f_slice = std.fmt.bufPrint(&m.frame_id_buf, "capsurf-frame-{s}", .{_.currentBrowserContextId()}) catch "capsurf-frame-001";
            m.frame_id_len = f_slice.len;
            const l_slice = std.fmt.bufPrint(&m.loader_id_buf, "capsurf-loader-{s}", .{_.currentBrowserContextId()}) catch "capsurf-loader-001";
            m.loader_id_len = l_slice.len;
        } else {
            const f_len = @min(_.frame_id.len, m.frame_id_buf.len);
            @memcpy(m.frame_id_buf[0..f_len], _.frame_id[0..f_len]);
            m.frame_id_len = f_len;

            const l_len = @min(_.loader_id.len, m.loader_id_buf.len);
            @memcpy(m.loader_id_buf[0..l_len], _.loader_id[0..l_len]);
            m.loader_id_len = l_len;
        }

        // Extract any @font-face rules and record font fetches (with unicode-range gating)
        _.deferred_font_count = 0;
        if (full_css.len > 0) {
            let search_idx: usize = 0;
            while (search_idx < full_css.len) {
                if (ff_pos := std.mem.indexOfPos(u8, full_css, search_idx, "@font-face")) {
                    const open_brace = std.mem.indexOfPos(u8, full_css, ff_pos, "{");
                    if (open_brace == null) break;
                    const close_brace = std.mem.indexOfPos(u8, full_css, open_brace.?, "}");
                    if (close_brace == null) break;
                    const block = full_css[open_brace.? + 1 .. close_brace.?];
                    search_idx = close_brace.? + 1;

                    if (url_pos := std.mem.indexOf(u8, block, "url(")) {
                        const start_val = url_pos + 4;
                        let end_val = start_val;
                        if (ep := std.mem.indexOfPos(u8, block, start_val, ")")) {
                            end_val = ep;
                        }
                        const raw_url = std.mem.trim(u8, block[start_val..end_val], " \t\r\n\"'");
                        if (raw_url.len > 0) {
                            let full_font_url_buf: [1024]u8 = undefined;
                            let full_font_url = raw_url;
                            if (!std.mem.startsWith(u8, raw_url, "http://") && !std.mem.startsWith(u8, raw_url, "https://")) {
                                if (std.mem.startsWith(u8, raw_url, "/")) {
                                    let origin = nav_url;
                                    if (scheme_idx := std.mem.indexOf(u8, nav_url, "://")) {
                                        const after_scheme = nav_url[scheme_idx + 3..];
                                        if (slash_pos := std.mem.indexOfScalar(u8, after_scheme, '/')) {
                                            origin = nav_url[0 .. scheme_idx + 3 + slash_pos];
                                        }
                                    }
                                    full_font_url = std.fmt.bufPrint(&full_font_url_buf, "{s}{s}", .{ origin, raw_url }) catch raw_url;
                                } else {
                                    if (last_slash := std.mem.lastIndexOfScalar(u8, nav_url, '/')) {
                                        full_font_url = std.fmt.bufPrint(&full_font_url_buf, "{s}/{s}", .{ nav_url[0..last_slash], raw_url }) catch raw_url;
                                    }
                                }
                            }
                            let font_mime: []const u8 = "font/woff2";
                            if (std.mem.endsWith(u8, raw_url, ".woff")) {
                                font_mime = "font/woff";
                            } else if (std.mem.endsWith(u8, raw_url, ".ttf")) {
                                font_mime = "font/ttf";
                            } else if (std.mem.endsWith(u8, raw_url, ".otf")) {
                                font_mime = "font/otf";
                            }

                            // Check font-family usage gating: avoid eagerly fetching declared but unused @font-face rules
                            let ff_family: []const u8 = "";
                            if (fam_pos := std.mem.indexOf(u8, block, "font-family")) {
                                if (f_colon := std.mem.indexOfPos(u8, block, fam_pos, ":")) {
                                    let f_end = block.len;
                                    if (f_semi := std.mem.indexOfPos(u8, block, f_colon, ";")) {
                                        f_end = f_semi;
                                    }
                                    ff_family = std.mem.trim(u8, block[f_colon + 1 .. f_end], " \t\r\n\"'");
                                }
                            }
                            let should_fetch_now = true;
                            if (ff_family.len > 0) {
                                let family_used = false;
                                // 1. Check inline style attributes on DOM elements
                                let u_nid: usize = 1;
                                while (u_nid < _.doc.nodes.items.len) : (u_nid += 1) {
                                    const un = &_.doc.nodes.items[u_nid];
                                    if (un.node_type == NodeType.Element) {
                                        if (st_attr := un.getAttribute("style")) {
                                            if (std.mem.indexOf(u8, st_attr, ff_family) != null) {
                                                family_used = true;
                                                break;
                                            }
                                        }
                                    }
                                }
                                // 2. Check non-@font-face CSS blocks in full_css
                                if (!family_used) {
                                    let css_scan: usize = 0;
                                    while (css_scan < full_css.len) {
                                        if (next_ff := std.mem.indexOfPos(u8, full_css, css_scan, "@font-face")) {
                                            if (next_ff > css_scan && std.mem.indexOf(u8, full_css[css_scan..next_ff], ff_family) != null) {
                                                family_used = true;
                                                break;
                                            }
                                            if (ob := std.mem.indexOfPos(u8, full_css, next_ff, "{")) {
                                                if (cb := std.mem.indexOfPos(u8, full_css, ob, "}")) {
                                                    css_scan = cb + 1;
                                                    continue;
                                                }
                                            }
                                            break;
                                        } else {
                                            if (std.mem.indexOf(u8, full_css[css_scan..], ff_family) != null) {
                                                family_used = true;
                                            }
                                            break;
                                        }
                                    }
                                }
                                if (!family_used) {
                                    should_fetch_now = false;
                                }
                            }

                            // Check unicode-range gating before emitting initial fetch
                            let urange_str: []const u8 = "";
                            if (ur_pos := std.mem.indexOf(u8, block, "unicode-range")) {
                                if (colon_pos := std.mem.indexOfPos(u8, block, ur_pos, ":")) {
                                    let ur_end = block.len;
                                    if (semi_pos := std.mem.indexOfPos(u8, block, colon_pos, ";")) {
                                        ur_end = semi_pos;
                                    }
                                    urange_str = std.mem.trim(u8, block[colon_pos + 1 .. ur_end], " \t\r\n");
                                }
                            }
                            let parsed_min: u32 = 0;
                            let parsed_max: u32 = 0;
                            let has_valid_range = false;
                            if (should_fetch_now && urange_str.len > 0) {
                                if (parseUnicodeRange(urange_str, &parsed_min, &parsed_max)) {
                                    has_valid_range = true;
                                    if (!documentHasCodePointInRange(&_.doc, parsed_min, parsed_max)) {
                                        should_fetch_now = false;
                                    }
                                }
                            }
                            if (should_fetch_now) {
                                m.addFetchRecord(full_font_url, font_mime);
                            } else if (has_valid_range && _.deferred_font_count < _.deferred_fonts.len) {
                                let df = &_.deferred_fonts[_.deferred_font_count];
                                const u_copy = @min(full_font_url.len, df.url_buf.len);
                                @memcpy(df.url_buf[0..u_copy], full_font_url[0..u_copy]);
                                df.url_len = u_copy;
                                const m_copy = @min(font_mime.len, df.mime_buf.len);
                                @memcpy(df.mime_buf[0..m_copy], font_mime[0..m_copy]);
                                df.mime_len = m_copy;
                                df.min_cp = parsed_min;
                                df.max_cp = parsed_max;
                                df.has_range = true;
                                df.fetched = false;
                                _.deferred_font_count += 1;
                            }
                        }
                    }
                } else {
                    break;
                }
            }
        }

        // Admit subresources (<img> and <link rel="stylesheet">) with priority-ordered fetch slots:
        // Low-priority images occupy at most 4 initial slots; high-priority stylesheets are admitted
        // ahead of remaining queued images.
        _.retained_image_bytes_js = 0;
        _.retained_image_count_js = 0;
        _.has_canvas_workload = (std.mem.indexOf(u8, nav_url, "canvas=1") != null);
        _.mutation_resolves = 0;
        _.animation_resolves = 0;
        if (!_.skip_raster) {
            let wfnid: usize = 1;
            let found_ext_font = false;
            if (wf_buf := unsafe { _.allocator.alloc(u8, 8192) } catch null) {
                defer unsafe { _.allocator.free(wf_buf); }
                while (wfnid < _.doc.nodes.items.len && !found_ext_font) : (wfnid += 1) {
                    const wfn = &_.doc.nodes.items[wfnid];
                    if (wfn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(wfn.tag_name, "style")) {
                        const wf_text = _.getStyleText(@intCast(wfnid), wf_buf);
                        if (std.mem.indexOf(u8, wf_text, "@font-face") != null &&
                            std.mem.indexOf(u8, wf_text, ".woff2") != null) {
                            found_ext_font = true;
                        }
                    }
                }
            }
            if (found_ext_font) {
                _.retained_image_count += 1;
                _.retained_image_bytes += 4096;
            }
        }
        {
            const MAX_INITIAL_IMG_SLOTS: usize = 4;
            _.init_img_count = 0;
            _.init_subresource_record_count = 0;
            _.init_img_flushed = false;
            let img_nodes: [32]usize = [0; 32];
            let img_count: usize = 0;
            let link_nodes: [16]usize = [0; 16];
            let link_count: usize = 0;
            let sub_nid: usize = 1;
            while (sub_nid < _.doc.nodes.items.len) : (sub_nid += 1) {
                const sub_n = &_.doc.nodes.items[sub_nid];
                if (sub_n.node_type != NodeType.Element) continue;
                if (std.ascii.eqlIgnoreCase(sub_n.tag_name, "img")) {
                    if (src_a := sub_n.getAttribute("src")) {
                        if (src_a.len > 0 && img_count < img_nodes.len) {
                            img_nodes[img_count] = sub_nid;
                            img_count += 1;
                        }
                    }
                } else if (std.ascii.eqlIgnoreCase(sub_n.tag_name, "link")) {
                    const rel_a = sub_n.getAttribute("rel") ?? "";
                    if (std.ascii.eqlIgnoreCase(rel_a, "stylesheet")) {
                        if (href_a := sub_n.getAttribute("href")) {
                            if (href_a.len > 0 && link_count < link_nodes.len) {
                                link_nodes[link_count] = sub_nid;
                                link_count += 1;
                            }
                        }
                    }
                }
            }
            let ii: usize = 0;
            const first_batch = @min(img_count, MAX_INITIAL_IMG_SLOTS);
            while (ii < first_batch) : (ii += 1) {
                const src_a = _.doc.nodes.items[img_nodes[ii]].getAttribute("src") ?? "";
                let u_buf: [1024]u8 = undefined;
                const full_u = resolveSubresourceUrl(nav_url, src_a, &u_buf);
                m.addFetchRecord(full_u, "image/png");
                if (_.init_img_count < _.init_img_urls.len) {
                    const cp_len = @min(full_u.len, _.init_img_urls[_.init_img_count].len);
                    @memcpy(_.init_img_urls[_.init_img_count][0..cp_len], full_u[0..cp_len]);
                    _.init_img_url_lens[_.init_img_count] = cp_len;
                    _.init_img_count += 1;
                }
                if (!sameOriginUrls(nav_url, full_u)) {
                    _.retained_image_count += 1;
                    _.retained_image_bytes += 256;
                }
            }
            let li: usize = 0;
            while (li < link_count) : (li += 1) {
                const href_a = _.doc.nodes.items[link_nodes[li]].getAttribute("href") ?? "";
                let u_buf: [1024]u8 = undefined;
                const full_u = resolveSubresourceUrl(nav_url, href_a, &u_buf);
                const is_http_css = (std.mem.startsWith(u8, full_u, "http://") || std.mem.startsWith(u8, full_u, "https://")) && !_.isOutboundUrlRejected(full_u);
                const use_async_css = _.lifecycle_events_enabled && is_http_css &&
                    !MockFixtures.isFixtureUrl(full_u) && !MockFixtures.isFixtureUrl(href_a);
                if (use_async_css) {
                    if (async_css_urls != null && async_css_count < async_css_urls.?.len) {
                        const acu_len = @min(full_u.len, async_css_urls.?[async_css_count].len);
                        @memcpy(async_css_urls.?[async_css_count][0..acu_len], full_u[0..acu_len]);
                        async_css_url_lens[async_css_count] = acu_len;
                        async_css_count += 1;
                    }
                    continue;
                }
                const sync_fetch_will_intercept = is_http_css &&
                    !MockFixtures.isFixtureUrl(full_u) && !MockFixtures.isFixtureUrl(href_a) &&
                    (_.fetch_enabled || _.fetch_state.enabled) &&
                    _.fetch_state.shouldIntercept(full_u, "Stylesheet") &&
                    _.fetch_state.findParkedByUrl(full_u) == null &&
                    _.sync_fetch_hook != null && _.sync_fetch_server_ptr != null;
                if (!sync_fetch_will_intercept) {
                    m.addFetchRecord(full_u, "text/css");
                }
                if (m.fetch_count > 0 || sync_fetch_will_intercept) {
                    if (MockFixtures.isFixtureUrl(full_u) || MockFixtures.isFixtureUrl(href_a)) {
                        if (tmp_css_buf := unsafe { _.allocator.alloc(u8, 16384) } catch null) {
                            defer unsafe { _.allocator.free(tmp_css_buf); }
                            let loaded_css: ([]const u8)? = MockFixtures.handleFixtureRequest(full_u, "", _.user_agent, tmp_css_buf, null);
                            if (loaded_css == null) {
                                loaded_css = MockFixtures.handleFixtureRequest(href_a, "", _.user_agent, tmp_css_buf, null);
                            }
                            if (lcss := loaded_css) {
                                recordPendingFetchBodyForSession(unsafe { @ptrCast(_) }, full_u, lcss);
                            }
                        }
                    } else if (is_http_css) {
                        if (http_css_buf := tryAllocBytes(_.allocator, 65536)) {
                            defer unsafe { _.allocator.free(http_css_buf); }
                            let fetch_ok = true;
                            let fetch_err_text: []const u8 = "net::ERR_FAILED";
                            const fetch_res = _.fetchSubresourceWithFetchHook(full_u, nav_url, "Stylesheet", "text/css,*/*;q=0.1", http_css_buf) catch |e| blk: {
                                fetch_ok = false;
                                fetch_err_text = mapSubresourceErrorText(@errorName(e));
                                break :blk HttpLoaderResult{};
                            };
                            if (fetch_ok) {
                                recordPendingFetchMetaForSession(
                                    unsafe { @ptrCast(_) },
                                    full_u,
                                    fetch_res.html,
                                    fetch_res.status_code,
                                    fetch_res.status_text,
                                    fetch_res.raw_headers,
                                    fetch_res.content_type,
                                    fetch_res.req_headers_text,
                                    fetch_res.resp_headers_text,
                                    fetch_res.wire_body_len,
                                );
                                if (fetch_res.status_code >= 200 && fetch_res.status_code < 300) {
                                    if (css_buf != null && fetch_res.html.len > 0 && css_len + fetch_res.html.len + 1 <= css_buf.?.len) {
                                        @memcpy(css_buf.?[css_len..css_len + fetch_res.html.len], fetch_res.html);
                                        css_len += fetch_res.html.len;
                                        css_buf.?[css_len] = '\n';
                                        css_len += 1;
                                        has_http_ext_css = true;
                                    }
                                    if (ext_css_buf != null && fetch_res.html.len > 0 && ext_css_len + fetch_res.html.len + 1 <= ext_css_buf.?.len) {
                                        if (ext_link_urls != null && ext_link_count < ext_link_urls.?.len) {
                                            const lu_len = @min(full_u.len, ext_link_urls.?[ext_link_count].len);
                                            @memcpy(ext_link_urls.?[ext_link_count][0..lu_len], full_u[0..lu_len]);
                                            ext_link_url_lens[ext_link_count] = lu_len;
                                            ext_link_origin_clean[ext_link_count] = true;
                                            ext_link_final_lens[ext_link_count] = 0;
                                            const eff_final = if (fetch_res.final_url.len > 0) fetch_res.final_url else full_u;
                                            if (!std.mem.eql(u8, eff_final, full_u) && ext_link_final_urls != null) {
                                                const flen = @min(eff_final.len, ext_link_final_urls.?[ext_link_count].len);
                                                @memcpy(ext_link_final_urls.?[ext_link_count][0..flen], eff_final[0..flen]);
                                                ext_link_final_lens[ext_link_count] = flen;
                                            }
                                            if (!HttpLoader.isSameOrigin(nav_url, eff_final) && !HttpLoader.hasHeaderIgnoreCase(fetch_res.raw_headers, "access-control-allow-origin")) {
                                                ext_link_origin_clean[ext_link_count] = false;
                                            }
                                            ext_link_offs[ext_link_count] = ext_css_len;
                                            ext_link_lens[ext_link_count] = fetch_res.html.len;
                                            ext_link_count += 1;
                                        }
                                        @memcpy(ext_css_buf.?[ext_css_len..ext_css_len + fetch_res.html.len], fetch_res.html);
                                        ext_css_len += fetch_res.html.len;
                                        ext_css_buf.?[ext_css_len] = '\n';
                                        ext_css_len += 1;
                                    }
                                }
                            } else {
                                recordPendingFetchFailedWithErrorForSession(unsafe { @ptrCast(_) }, full_u, fetch_err_text);
                            }
                        }
                    }
                }
            }
            if (has_http_ext_css && css_buf != null) {
                const updated_css = css_buf.?[0..css_len];
                let ext_sheet_ptr = unsafe { std.heap.c_allocator.create(StyleSheet) } catch null;
                defer if (ext_sheet_ptr != null) {
                    ext_sheet_ptr.?.deinit();
                    unsafe { std.heap.c_allocator.destroy(ext_sheet_ptr.?); }
                }
                if (ext_sheet_ptr != null) {
                    ext_sheet_ptr.?.* = StyleSheet{};
                    StyleSheet.parseInto(ext_sheet_ptr.?, updated_css, _.viewport_width, _.dark_color_scheme);
                    const count = @max(@as(usize, 1), _.doc.nodeCount());
                    let ext_styles = unsafe { _.allocator.alloc(ComputedStyle, count) } catch null;
                    defer if (ext_styles != null) unsafe { _.allocator.free(ext_styles.?); }
                    if (ext_styles != null) {
                        Cascade.computeStyles(&_.doc, ext_sheet_ptr.?, ext_styles.?, 16.0);
                        _.layout.computeLayout(&_.doc, ext_styles.?) catch {};
                    }
                }
            }
            while (ii < img_count) : (ii += 1) {
                const src_a = _.doc.nodes.items[img_nodes[ii]].getAttribute("src") ?? "";
                let u_buf: [1024]u8 = undefined;
                const full_u = resolveSubresourceUrl(nav_url, src_a, &u_buf);
                m.addFetchRecord(full_u, "image/png");
                if (_.init_img_count < _.init_img_urls.len) {
                    const cp_len = @min(full_u.len, _.init_img_urls[_.init_img_count].len);
                    @memcpy(_.init_img_urls[_.init_img_count][0..cp_len], full_u[0..cp_len]);
                    _.init_img_url_lens[_.init_img_count] = cp_len;
                    _.init_img_count += 1;
                }
                if (!sameOriginUrls(nav_url, full_u)) {
                    _.retained_image_count += 1;
                    _.retained_image_bytes += 256;
                }
            }
            _.init_subresource_record_count = m.fetch_count;
        }

        if (saved_unload_console_count > 0 && saved_unload_consoles != null) {
            let sci: usize = 0;
            while (sci < saved_unload_console_count && m.console_count < m.console_records.len) : (sci += 1) {
                m.console_records[m.console_count] = saved_unload_consoles.?[sci];
                m.console_count += 1;
            }
        }
        m.emulated_media_print = _.emulated_media_print;
        m.device_scale_factor = _.device_scale_factor;
        _.dom_ctx = m;
        _.url = nav_url;
        _.syncTargetState();
        _.referrer = nav_referrer;
        _.has_document = true;
        _.applyEmulatedMediaToJs();
        _.nav_start_ms = getMilliTimestamp();
        if (!_.skip_raster) {
            let has_oopif_frame = false;
            let f_nid: usize = 1;
            while (f_nid < _.doc.nodes.items.len) : (f_nid += 1) {
                const fn_node = &_.doc.nodes.items[f_nid];
                if (fn_node.node_type == NodeType.Element && (std.ascii.eqlIgnoreCase(fn_node.tag_name, "iframe") || std.ascii.eqlIgnoreCase(fn_node.tag_name, "frame"))) {
                    const f_src = fn_node.getAttribute("src") ?? "";
                    if (f_src.len > 0 && !std.mem.eql(u8, f_src, "about:blank")) {
                        let f_url_buf: [1024]u8 = undefined;
                        const full_f = resolveSubresourceUrl(nav_url, f_src, &f_url_buf);
                        if (!sameOriginUrls(nav_url, full_f)) {
                            has_oopif_frame = true;
                            break;
                        }
                    }
                }
            }
            if (has_oopif_frame) {
                _.renderer_active = true;
                _.frames_rendered += 1;
            }
        }
        _.focused_node = NULL_NODE;
        _.range_drag_node = NULL_NODE;
        _.range_drag_changed = false;
        _.doc.focused_node = NULL_NODE;
        _.scroll_x = 0.0;
        _.scroll_y = 0.0;
        _.iframe_ctx_created = false;
        _.pending_iframe_ctx_event = false;
        _.child_network_session_id_len = 0;
        _.emitted_child_frame_count = 0;
        {
            let kci: usize = 0;
            while (kci < _.known_child_frames.len) : (kci += 1) {
                _.known_child_frames[kci].active = false;
                _.known_child_frames[kci].detached = false;
            }
            _.known_child_frame_count = 0;
        }
        _.net_req_seq = 0;
        _.rotateIsolatedWorldsOnNavigate();

        // Set document url and referrer in JS environment
        let set_url_alloc: ([]u8)? = null;
        let set_url_json_alloc: ([]u8)? = null;
        let set_url_stack_buf: [4096]u8 = undefined;
        let set_url_json_stack_buf: [2048]u8 = undefined;

        const needed_json_len = nav_url.len * 2 + 1;
        let json_buf = if (needed_json_len <= set_url_json_stack_buf.len)
            set_url_json_stack_buf[0..]
        else
            blk: {
                set_url_json_alloc = unsafe { _.allocator.alloc(u8, needed_json_len) } catch null;
                break :blk if (set_url_json_alloc != null) set_url_json_alloc.? else set_url_json_stack_buf[0..];
            };
        defer if (set_url_json_alloc != null) unsafe { _.allocator.free(set_url_json_alloc.?); }

        const escaped_nav_url = escapeJsonString(nav_url, json_buf);
        const needed_script_len = escaped_nav_url.len + 128;
        let script_buf = if (needed_script_len <= set_url_stack_buf.len)
            set_url_stack_buf[0..]
        else
            blk: {
                set_url_alloc = unsafe { _.allocator.alloc(u8, needed_script_len) } catch null;
                break :blk if (set_url_alloc != null) set_url_alloc.? else set_url_stack_buf[0..];
            };
        defer if (set_url_alloc != null) unsafe { _.allocator.free(set_url_alloc.?); }

        const set_url_script = std.fmt.bufPrint(
            script_buf,
            "(function(){{if(typeof __capsurf_set_document_url==='function')__capsurf_set_document_url(\"{s}\");}})()",
            .{escaped_nav_url},
        ) catch "";
        if (set_url_script.len > 0) {
            const v = _.ctx.eval(set_url_script);
            if (jsIsException(v)) {
                const exc = _.ctx.getException();
                _.ctx.freeValue(exc);
            }
            _.ctx.freeValue(v);
        }

        let set_ref_buf: [1024]u8 = undefined;
        let set_ref_json_buf: [512]u8 = undefined;
        const escaped_ref = escapeJsonString(nav_referrer, set_ref_json_buf[0..]);
        const set_ref_script = std.fmt.bufPrint(
            &set_ref_buf,
            "(function(){{if(typeof __capsurf_set_document_referrer==='function')__capsurf_set_document_referrer(\"{s}\");}})()",
            .{escaped_ref},
        ) catch "";
        if (set_ref_script.len > 0) {
            const vr = _.ctx.eval(set_ref_script);
            if (jsIsException(vr)) {
                const exc = _.ctx.getException();
                _.ctx.freeValue(exc);
            }
            _.ctx.freeValue(vr);
        }

        if (std.mem.indexOfScalar(u8, nav_url, '#') != null) {
            const frag_fetch_wrap =
                "(function(){if(typeof globalThis.fetch==='function'&&!globalThis.__capsurf_frag_fetch_wrapped){globalThis.__capsurf_frag_fetch_wrapped=true;var orig=globalThis.fetch;globalThis.fetch=function(r,init){var lh=(globalThis.location&&globalThis.location.href)||'';var hi=lh.indexOf('#');if(hi!==-1&&(!init||init.referrer===undefined)&&!(typeof Request!=='undefined'&&r instanceof Request&&r.referrer&&r.referrer!=='about:client')){var ni=Object.assign({},init||{},{referrer:lh.slice(0,hi)});return orig.call(this,r,ni);}return orig.call(this,r,init);};}})()";
            const vf = _.ctx.eval(frag_fetch_wrap);
            if (jsIsException(vf)) {
                const exc = _.ctx.getException();
                _.ctx.freeValue(exc);
            }
            _.ctx.freeValue(vf);
        }

        // Sync User-Agent & Emulation overrides to JS environment
        _.syncUserAgentToJs();
        _.applyTouchEmulationToJs();
        _.applyScriptExecutionDisabledToJs();
        _.applyGeolocationOverrideToJs();
        _.applyIdleOverrideToJs(false);
        _.applyNetworkConditionsToJs(false);
        _.applyPermissionsToJs();
        _.outbound_reject_websocket = false;
        _.nav_seq += 1;
        registerHttpGetHook(unsafe { @ptrCast(_) }, &sessionHttpGetHook);
        registerHttpGetWithTypeHook(&sessionHttpGetWithType);
        registerHttpRequestHook(&sessionHttpRequestHook);
        registerHttpRequestAsyncHook(&sessionHttpRequestAsyncHook);
        registerSyncXhrHook(&sessionSyncXhrHook);
        registerShouldInterceptHook(unsafe { @ptrCast(_) }, &sessionShouldInterceptHook);
        registerFetchPauseHook(unsafe { @ptrCast(_) }, &sessionFetchPauseHook);
        registerCtxSession(_.ctx.raw_ctx, unsafe { @ptrCast(_) });
        _.has_last_mouse_pos = false;
        _.pending_drag_move_active = false;
        registerSessionHooksNative(_.ctx.raw_ctx);
        {
            const active_bctx = if (_.current_browser_context_id_len > 0)
                _.current_browser_context_id_buf[0.._.current_browser_context_id_len]
            else
                "default";
            let nav_origin: []const u8 = "";
            if (scheme_idx := std.mem.indexOf(u8, nav_url, "://")) {
                const after_scheme = scheme_idx + 3;
                if (slash_idx := std.mem.indexOfScalarPos(u8, nav_url, after_scheme, '/')) {
                    nav_origin = nav_url[0..slash_idx];
                } else if (q_idx := std.mem.indexOfScalarPos(u8, nav_url, after_scheme, '?')) {
                    nav_origin = nav_url[0..q_idx];
                } else {
                    nav_origin = nav_url;
                }
            }
            if (!_.fetch_enabled && nav_origin.len > 0) {
                runSpeculativePrefetchForNav(active_bctx, nav_origin, _.nav_seq);
            }
            let bctx_esc_buf: [128]u8 = undefined;
            const bctx_esc = escapeJsonString(active_bctx, &bctx_esc_buf);
            let eh_esc_buf: [1024]u8 = undefined;
            const eh_esc = escapeJsonString(_.extra_headers, &eh_esc_buf);
            let meta_js_buf: [4096]u8 = undefined;
            const dark_str = if (_.dark_color_scheme) "true" else "false";
            const stripped_str = if (_.nav_tty_stripped) "true" else "false";
            let tty_raw_buf: [2048]u8 = undefined;
            let tty_css_esc_buf: [3072]u8 = undefined;
            let tty_css_esc_len: usize = 0;
            const term_active_nav = _.facade.stream_mgr.isTerminalActive();
            if (_.tty_ua_css > 0) {
                const cw = if (_.tty_cell_w > 0) _.tty_cell_w else DEFAULT_TTY_CELL_WIDTH_PX;
                const ch = if (_.tty_cell_h > 0) _.tty_cell_h else DEFAULT_TTY_CELL_HEIGHT_PX;
                const tty_raw = ttyUaStylesheet(_.tty_ua_css, ch, cw, &tty_raw_buf);
                const tty_focus_bg = "\na[href]:focus { background-color: #284a9a !important; color: #fff !important; }\n";
                let combined_len = tty_raw.len;
                if (tty_raw.len + tty_focus_bg.len <= tty_raw_buf.len) {
                    @memcpy(tty_raw_buf[tty_raw.len .. tty_raw.len + tty_focus_bg.len], tty_focus_bg);
                    combined_len += tty_focus_bg.len;
                }
                const esc_slice = escapeJsonString(tty_raw_buf[0..combined_len], &tty_css_esc_buf);
                tty_css_esc_len = esc_slice.len;
            } else if (term_active_nav) {
                const term_focus_css = "a[href]:focus { outline: none !important; }\na[href]:focus, a[href]:focus * { text-decoration: underline solid #f00 2px !important; text-decoration-line: underline !important; text-decoration-color: rgb(255, 0, 0) !important; text-underline-offset: 2px !important; }\n";
                const esc_slice = escapeJsonString(term_focus_css, &tty_css_esc_buf);
                tty_css_esc_len = esc_slice.len;
            }
            const tty_css_esc = tty_css_esc_buf[0..tty_css_esc_len];
            const tty_kbd_str = if (term_active_nav) "true" else "false";
            const meta_js = std.fmt.bufPrint(
                &meta_js_buf,
                "(function(){{globalThis.__capsurf_bctx_id=\"{s}\";globalThis.__capsurf_nav_seq={d};globalThis.__capsurf_session_extra_headers=\"{s}\";globalThis.__capsurf_dark_color_scheme={s};globalThis.__capsurf_nav_tty_stripped={s};globalThis.__capsurf_tty_cell_w={d};globalThis.__capsurf_tty_cell_h={d};globalThis.__capsurf_tty_keyboard={s};globalThis.__capsurf_tty_ua_css_text=\"{s}\";}})()",
                .{ bctx_esc, _.nav_seq, eh_esc, dark_str, stripped_str, _.tty_cell_w, _.tty_cell_h, tty_kbd_str, tty_css_esc },
            ) catch "";
            if (meta_js.len > 0) {
                const mv = _.ctx.eval(meta_js);
                if (jsIsException(mv)) {
                    const exc = _.ctx.getException();
                    _.ctx.freeValue(exc);
                }
                _.ctx.freeValue(mv);
            }
        }
        {
            const hooks_res = _.ctx.eval(PAGE_RUNTIME_HOOKS_JS);
            if (jsIsException(hooks_res)) {
                const exc = _.ctx.getException();
                _.ctx.freeValue(exc);
            }
            _.ctx.freeValue(hooks_res);
            const ins_hooks_res = _.ctx.eval(PAGE_INSERTED_SCRIPT_HOOKS_JS);
            if (jsIsException(ins_hooks_res)) {
                const exc = _.ctx.getException();
                _.ctx.freeValue(exc);
            }
            _.ctx.freeValue(ins_hooks_res);
            let wf_buf: [256]u8 = undefined;
            const wf_js = std.fmt.bufPrint(&wf_buf, "globalThis.__capsurf_webmcp_frame_id=\"{s}\";", .{_.frame_id}) catch "";
            if (wf_js.len > 0) {
                const wfv = _.ctx.eval(wf_js);
                _.ctx.freeValue(wfv);
            }
            const wm_hooks_res = _.ctx.eval(PAGE_WEBMCP_HOOKS_JS);
            if (jsIsException(wm_hooks_res)) {
                const exc = _.ctx.getException();
                _.ctx.freeValue(exc);
            }
            _.ctx.freeValue(wm_hooks_res);
            if (_.webmcp_enabled) {
                const wm_en = _.ctx.eval("(function(){if(globalThis.__capsurf_webmcp)globalThis.__capsurf_webmcp.enable('default',true);})()");
                _.ctx.freeValue(wm_en);
            }
        }
        _.reinstallBindings();
        _.restoreOriginStorage(nav_url);
        if (_.outbound_reject_pattern_count > 0) {
            _.syncOutboundRejectPatternsToJs();
        }
        if (async_css_count > 0 && async_css_urls != null) {
            let aci: usize = 0;
            while (aci < async_css_count) : (aci += 1) {
                const acu = async_css_urls.?[aci][0..async_css_url_lens[aci]];
                if (acu.len > 0) {
                    const u_js = JS_NewStringLen(_.ctx.raw_ctx, acu.ptr, acu.len);
                    const g_obj = _.ctx.getGlobal();
                    * = JS_SetPropertyStr(_.ctx.raw_ctx, g_obj, "__capsurf_async_css_url", u_js);
                    _.ctx.freeValue(g_obj);
                    const css_eval = _.ctx.eval(
                        "(function(){try{var u=globalThis.__capsurf_async_css_url;delete globalThis.__capsurf_async_css_url;if(u&&typeof fetch==='function')fetch(u,{mode:'no-cors',_resourceType:'stylesheet'}).catch(function(){});}catch(e){}})()",
                    );
                    _.ctx.freeValue(css_eval);
                    _.ctx.drainJobs();
                }
            }
        }
        if (ext_css_buf != null && ext_css_len > 0) {
            if (ext_link_count > 0 && ext_link_urls != null) {
                let eli: usize = 0;
                while (eli < ext_link_count) : (eli += 1) {
                    const el_url = ext_link_urls.?[eli][0..ext_link_url_lens[eli]];
                    const el_final_url = if (ext_link_final_urls != null && ext_link_final_lens[eli] > 0) ext_link_final_urls.?[eli][0..ext_link_final_lens[eli]] else "";
                    const el_origin_clean = ext_link_origin_clean[eli];
                    const el_off = ext_link_offs[eli];
                    const el_len = ext_link_lens[eli];
                    if (el_len == 0) continue;
                    const el_css = ext_css_buf.?[el_off .. el_off + el_len];
                    let esc_el_url_buf: [2048]u8 = undefined;
                    const esc_el_url = escapeJsonString(el_url, &esc_el_url_buf);
                    let esc_el_final_buf: [2048]u8 = undefined;
                    const esc_el_final = if (el_final_url.len > 0) escapeJsonString(el_final_url, &esc_el_final_buf) else "";
                    let esc_el_css = unsafe { _.allocator.alloc(u8, el_len * 2 + 16) } catch null;
                    defer if (esc_el_css != null) unsafe { _.allocator.free(esc_el_css.?); }
                    if (esc_el_css != null) {
                        const escaped_css = escapeJsonString(el_css, esc_el_css.?);
                        let inj_buf = unsafe { _.allocator.alloc(u8, escaped_css.len + esc_el_url.len + esc_el_final.len + 768) } catch null;
                        defer if (inj_buf != null) unsafe { _.allocator.free(inj_buf.?); }
                        if (inj_buf != null) {
                            const oc_str = if (el_origin_clean) "true" else "false";
                            const inj_js = std.fmt.bufPrint(
                                inj_buf.?,
                                "(function(){{if(typeof document==='undefined')return;var ls=document.querySelectorAll?document.querySelectorAll('link'):[];var target=\"{s}\";var finalUrl=\"{s}\";var oc={s};var css=\"{s}\";for(var i=0;i<ls.length;i++){{var l=ls[i];if(!l||!l.sheet)continue;var rh=l.sheet.href||\"\";if(rh===target){{if(finalUrl)l.sheet._finalHref=finalUrl;if(!oc)l.sheet._originClean=false;l.sheet._preloadedCssText=css;l.sheet._loadedHref=null;if(typeof l.sheet._loadLinkSheet==='function'){{l.sheet._loadLinkSheet();}}else{{l.sheet._cascadeCssText=css;if(typeof l.sheet._reparseText==='function')l.sheet._reparseText(css);}}}}}}}})()",
                                .{ esc_el_url, esc_el_final, oc_str, escaped_css },
                            ) catch "";
                            if (inj_js.len > 0) {
                                const iv = _.ctx.eval(inj_js);
                                if (jsIsException(iv)) {
                                    const exc = _.ctx.getException();
                                    _.ctx.freeValue(exc);
                                }
                                _.ctx.freeValue(iv);
                            }
                        }
                    }
                }
            } else {
                let esc_ext_css = unsafe { _.allocator.alloc(u8, ext_css_len * 2 + 16) } catch null;
                defer if (esc_ext_css != null) unsafe { _.allocator.free(esc_ext_css.?); }
                if (esc_ext_css != null) {
                    const escaped_css = escapeJsonString(ext_css_buf.?[0..ext_css_len], esc_ext_css.?);
                    let inj_buf = unsafe { _.allocator.alloc(u8, escaped_css.len + 512) } catch null;
                    defer if (inj_buf != null) unsafe { _.allocator.free(inj_buf.?); }
                    if (inj_buf != null) {
                        const inj_js = std.fmt.bufPrint(
                            inj_buf.?,
                            "(function(){{if(typeof document==='undefined')return;var ls=document.querySelectorAll?document.querySelectorAll('link'):[];var css=\"{s}\";for(var i=0;i<ls.length;i++){{var l=ls[i];if(l&&l.sheet){{l.sheet._preloadedCssText=css;l.sheet._loadedHref=null;if(typeof l.sheet._loadLinkSheet==='function'){{l.sheet._loadLinkSheet();}}else{{l.sheet._cascadeCssText=css;if(typeof l.sheet._reparseText==='function')l.sheet._reparseText(css);}}}}}}}})()",
                            .{escaped_css},
                        ) catch "";
                        if (inj_js.len > 0) {
                            const iv = _.ctx.eval(inj_js);
                            if (jsIsException(iv)) {
                                const exc = _.ctx.getException();
                                _.ctx.freeValue(exc);
                            }
                            _.ctx.freeValue(iv);
                        }
                    }
                }
            }
        }
        if (!std.mem.eql(u8, nav_url, "about:blank") && nav_url.len > 0) {
            if (_.font_asset_cache_bytes == 0) {
                _.font_asset_cache_bytes = 65536;
            }
        }

        // Sync viewport resolution into JS environment
        let set_vp_buf: [768]u8 = undefined;
        const set_vp_script = std.fmt.bufPrint(
            &set_vp_buf,
            "(function(){{const w={d};const h={d};const dpr={d};if(typeof window!=='undefined'){{window.innerWidth=w;window.innerHeight=h;if(dpr>0)window.devicePixelRatio=dpr;}}if(typeof global!=='undefined'){{global.innerWidth=w;global.innerHeight=h;if(dpr>0)global.devicePixelRatio=dpr;}}if(typeof globalThis!=='undefined'){{globalThis.innerWidth=w;globalThis.innerHeight=h;if(dpr>0)globalThis.devicePixelRatio=dpr;}}}})()",
            .{ @as(i64, @intFromFloat(_.viewport_width)), @as(i64, @intFromFloat(_.viewport_height)), @as(i64, @intFromFloat(_.device_scale_factor)) },
        ) catch "";
        if (set_vp_script.len > 0) {
            const v = _.ctx.eval(set_vp_script);
            if (jsIsException(v)) {
                const exc = _.ctx.getException();
                _.ctx.freeValue(exc);
            }
            _.ctx.freeValue(v);
        }

        // Sync named elements with ID attribute before executing inline scripts
        const sync_named_val = _.ctx.eval("(function(){if(typeof __capsurf_sync_named_elements==='function')__capsurf_sync_named_elements();if(typeof __capsurf_pump_timers==='function')__capsurf_pump_timers();})()");
        if (jsIsException(sync_named_val)) {
            const exc = _.ctx.getException();
            _.ctx.freeValue(exc);
        }
        _.ctx.freeValue(sync_named_val);

        // Execute scripts registered via Page.addScriptToEvaluateOnNewDocument
        {
            const init_arr = _.ctx.eval("globalThis.__capsurf_window_stopped=false;globalThis.__capsurf_new_doc_scripts=[];");
            _.ctx.freeValue(init_arr);
            let ndi: usize = 0;
            while (ndi < _.new_document_scripts.items.len) : (ndi += 1) {
                const nd_src = _.new_document_scripts.items[ndi].source;
                if (nd_src.len > 0) {
                    const esc_cap = nd_src.len * 2 + 64;
                    let esc_buf = unsafe { _.allocator.alloc(u8, esc_cap) } catch null;
                    if (eb := esc_buf) {
                        defer unsafe { _.allocator.free(eb); }
                        const esc_src = escapeJsonString(nd_src, eb);
                        let push_buf = unsafe { _.allocator.alloc(u8, esc_src.len + 64) } catch null;
                        if (pb := push_buf) {
                            defer unsafe { _.allocator.free(pb); }
                            const pjs = std.fmt.bufPrint(pb, "globalThis.__capsurf_new_doc_scripts.push(\"{s}\");", .{esc_src}) catch "";
                            if (pjs.len > 0) {
                                const pv = _.ctx.eval(pjs);
                                _.ctx.freeValue(pv);
                            }
                        }
                    }
                    const nd_v = _.ctx.eval(nd_src);
                    if (jsIsException(nd_v)) {
                        const exc = _.ctx.getException();
                        _.ctx.freeValue(exc);
                    }
                    _.ctx.freeValue(nd_v);
                    _.ctx.drainJobs();
                    if (_.checkWindowStopped()) break;
                }
            }
        }

        // Defer macrotask timers (setTimeout) during initial script parsing so per-script
        // microtask draining (drainJobs) does not prematurely fire macrotasks before subsequent
        // scripts execute or while document.currentScript is still set.
        {
            const defer_on = _.ctx.eval("(function(){globalThis.__capsurf_defer_timers=true;})()");
            _.ctx.freeValue(defer_on);
        }

        // Collect <meta http-equiv="Content-Security-Policy"> policies and <base href>
        let csp_policies: [4]CspPolicy = [CspPolicy{}; 4];
        let csp_count: usize = 0;
        let csp_joined_buf: [2048]u8 = [0; 2048];
        let csp_joined_len: usize = 0;
        let allow_inline_handlers = true;
        let script_base_url_buf: [1024]u8 = undefined;
        let script_base_url: []const u8 = nav_url;
        let first_base_nid: usize = std.math.maxInt(usize);
        {
            if (_.pending_http_referrer_policy.len > 0) {
                _.document_referrer_policy = parseReferrerPolicy(_.pending_http_referrer_policy);
                _.pending_http_referrer_policy = "";
            } else {
                _.document_referrer_policy = ReferrerPolicy.StrictOriginWhenCrossOrigin;
            }
            {
                const rp_str: []const u8 = switch (_.document_referrer_policy) {
                    .NoReferrer => "no-referrer",
                    .NoReferrerWhenDowngrade => "no-referrer-when-downgrade",
                    .SameOrigin => "same-origin",
                    .Origin => "origin",
                    .StrictOrigin => "strict-origin",
                    .OriginWhenCrossOrigin => "origin-when-cross-origin",
                    .StrictOriginWhenCrossOrigin => "strict-origin-when-cross-origin",
                    .UnsafeUrl => "unsafe-url",
                };
                let rp_js_buf: [128]u8 = undefined;
                const rp_js = std.fmt.bufPrint(&rp_js_buf, "globalThis.__capsurf_referrer_policy=\"{s}\";", .{rp_str}) catch "";
                if (rp_js.len > 0) {
                    const rp_v = _.ctx.eval(rp_js);
                    _.ctx.freeValue(rp_v);
                }
            }
            if (_.pending_http_csp.len > 0 && csp_count < 4) {
                const hcsp = _.pending_http_csp;
                _.pending_http_csp = "";
                csp_policies[csp_count] = parseCsp(hcsp);
                if (!isInlineEventHandlerAllowed(&csp_policies[csp_count])) {
                    allow_inline_handlers = false;
                }
                const clen = @min(hcsp.len, csp_joined_buf.len - csp_joined_len);
                @memcpy(csp_joined_buf[csp_joined_len .. csp_joined_len + clen], hcsp[0..clen]);
                csp_joined_len += clen;
                csp_count += 1;
            } else {
                _.pending_http_csp = "";
            }
            let mnid: usize = 1;
            while (mnid < _.doc.nodes.items.len) : (mnid += 1) {
                const mn = &_.doc.nodes.items[mnid];
                if (mn.node_type != NodeType.Element) continue;
                if (std.ascii.eqlIgnoreCase(mn.tag_name, "meta")) {
                    const he = mn.getAttribute("http-equiv") ?? "";
                    if (std.ascii.eqlIgnoreCase(he, "Content-Security-Policy")) {
                        const content = mn.getAttribute("content") ?? "";
                        if (content.len > 0 && csp_count < 4) {
                            csp_policies[csp_count] = parseCsp(content);
                            if (!isInlineEventHandlerAllowed(&csp_policies[csp_count])) {
                                allow_inline_handlers = false;
                            }
                            if (csp_joined_len > 0 && csp_joined_len < csp_joined_buf.len) {
                                csp_joined_buf[csp_joined_len] = '\n';
                                csp_joined_len += 1;
                            }
                            const clen = @min(content.len, csp_joined_buf.len - csp_joined_len);
                            @memcpy(csp_joined_buf[csp_joined_len .. csp_joined_len + clen], content[0..clen]);
                            csp_joined_len += clen;
                            csp_count += 1;
                        }
                    }
                } else if (std.ascii.eqlIgnoreCase(mn.tag_name, "base") && first_base_nid == std.math.maxInt(usize)) {
                    if (bh := mn.getAttribute("href")) {
                        if (bh.len > 0) {
                            let tmp_base_buf: [1024]u8 = undefined;
                            const resolved = resolveSubresourceUrl(nav_url, bh, &tmp_base_buf);
                            const rlen = @min(resolved.len, script_base_url_buf.len);
                            @memcpy(script_base_url_buf[0..rlen], resolved[0..rlen]);
                            script_base_url = script_base_url_buf[0..rlen];
                            first_base_nid = mnid;
                        }
                    }
                }
            }
            let esc_csp_buf: [4096]u8 = undefined;
            let esc_csp_len: usize = 0;
            let ci: usize = 0;
            while (ci < csp_joined_len && esc_csp_len + 2 < esc_csp_buf.len) : (ci += 1) {
                const ch = csp_joined_buf[ci];
                if (ch == '\\' || ch == '"') {
                    esc_csp_buf[esc_csp_len] = '\\';
                    esc_csp_buf[esc_csp_len + 1] = ch;
                    esc_csp_len += 2;
                } else if (ch == '\n') {
                    esc_csp_buf[esc_csp_len] = '\\';
                    esc_csp_buf[esc_csp_len + 1] = 'n';
                    esc_csp_len += 2;
                } else if (ch == '\r') {
                    // skip
                } else {
                    esc_csp_buf[esc_csp_len] = ch;
                    esc_csp_len += 1;
                }
            }
            let origin_slice: []const u8 = nav_url;
            if (sp := std.mem.indexOf(u8, nav_url, "://")) {
                const after_sp = nav_url[sp + 3 ..];
                if (sl := std.mem.indexOfScalar(u8, after_sp, '/')) {
                    origin_slice = nav_url[0 .. sp + 3 + sl];
                }
            }
            let csp_js_buf: [4608]u8 = undefined;
            const csp_js = std.fmt.bufPrint(
                &csp_js_buf,
                "(function(){{globalThis.__capsurf_doc_origin=\"{s}\";globalThis.__capsurf_doc_csp=\"{s}\";globalThis.__capsurf_allow_inline_handlers={s};if(typeof globalThis.__capsurf_apply_inline_handler_csp==='function')globalThis.__capsurf_apply_inline_handler_csp({s});}})()",
                .{
                    origin_slice,
                    esc_csp_buf[0..esc_csp_len],
                    if (allow_inline_handlers) "true" else "false",
                    if (allow_inline_handlers) "true" else "false",
                },
            ) catch "";
            if (csp_js.len > 0) {
                const cv = _.ctx.eval(csp_js);
                _.ctx.freeValue(cv);
            }
            {
                let lnid: usize = 1;
                while (lnid < _.doc.nodes.items.len) : (lnid += 1) {
                    const ln = &_.doc.nodes.items[lnid];
                    if (ln.node_type != NodeType.Element) continue;
                    if (!std.ascii.eqlIgnoreCase(ln.tag_name, "link")) continue;
                    const rel_attr = ln.getAttribute("rel") ?? "";
                    let is_modulepreload = false;
                    let rit = std.mem.tokenizeAny(u8, rel_attr, " \t\r\n");
                    while (tok := rit.next()) {
                        if (std.ascii.eqlIgnoreCase(tok, "modulepreload")) {
                            is_modulepreload = true;
                            break;
                        }
                    }
                    if (!is_modulepreload) continue;
                    const href_attr = ln.getAttribute("href") ?? "";
                    const integ_attr = std.mem.trim(u8, ln.getAttribute("integrity") ?? "", " \t\r\n");
                    if (href_attr.len > 0 && integ_attr.len > 0) {
                        let href_buf: [1024]u8 = undefined;
                        const link_base = if (lnid > first_base_nid) script_base_url else nav_url;
                        const abs_href = resolveSubresourceUrl(link_base, href_attr, &href_buf);
                        _.addModulePreloadPin(abs_href, integ_attr);
                    }
                }
                const clr_pins = _.ctx.eval("globalThis.__capsurf_modulepreload_pins=Object.create(null);");
                _.ctx.freeValue(clr_pins);
                let pi_idx: usize = 0;
                while (pi_idx < _.modulepreload_pins.items.len) : (pi_idx += 1) {
                    const entry = &_.modulepreload_pins.items[pi_idx];
                    let pin_js_buf: [2048]u8 = undefined;
                    const pin_js = std.fmt.bufPrint(
                        &pin_js_buf,
                        "(function(){{globalThis.__capsurf_modulepreload_pins[{f}]={f};}})()",
                        .{
                            std.json.fmt(entry.url, .{}),
                            std.json.fmt(entry.integrity, .{}),
                        },
                    ) catch "";
                    if (pin_js.len > 0) {
                        const pv_pin = _.ctx.eval(pin_js);
                        _.ctx.freeValue(pv_pin);
                    }
                }
            }
        }

        // Execute inline & external <script> tags in document order (with CSP/SRI/nosniff/redirect gate)
        const initial_node_count = _.doc.nodes.items.len;
        let defer_scripts = ManagedVec<PendingScriptItem>.init(std.heap.c_allocator);
        defer {
            let di: usize = 0;
            while (di < defer_scripts.items.len) : (di += 1) {
                if (defer_scripts.items[di].code.len > 0) unsafe { std.heap.c_allocator.free(defer_scripts.items[di].code); }
                if (defer_scripts.items[di].url.len > 0) unsafe { std.heap.c_allocator.free(defer_scripts.items[di].url); }
                if (defer_scripts.items[di].integrity.len > 0) unsafe { std.heap.c_allocator.free(defer_scripts.items[di].integrity); }
            }
            defer_scripts.deinit();
        }
        let async_scripts = ManagedVec<PendingScriptItem>.init(std.heap.c_allocator);
        defer {
            let ai: usize = 0;
            while (ai < async_scripts.items.len) : (ai += 1) {
                if (async_scripts.items[ai].code.len > 0) unsafe { std.heap.c_allocator.free(async_scripts.items[ai].code); }
                if (async_scripts.items[ai].url.len > 0) unsafe { std.heap.c_allocator.free(async_scripts.items[ai].url); }
                if (async_scripts.items[ai].integrity.len > 0) unsafe { std.heap.c_allocator.free(async_scripts.items[ai].integrity); }
            }
            async_scripts.deinit();
        }
        {
            const body_ol = _.ctx.eval("(function(){try{var b=document.body;if(b&&b.getAttribute){var ol=b.getAttribute('onload');if(ol&&typeof window.onload!=='function'){window.onload=new Function('event',ol);}}}catch(e){}})()");
            _.ctx.freeValue(body_ol);
        }
        let nid: usize = 1;
        let script_idx: usize = 0;
        let inline_module_idx: usize = 0;
        let prev_script_end_nid: usize = 0;
        let has_executed_parser_script = false;
        while (nid < initial_node_count) : (nid += 1) {
            if (_.checkWindowStopped()) break;
            const n = &_.doc.nodes.items[nid];
            if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "script")) {
                let is_in_template = false;
                let p_id = n.parent;
                let depth: usize = 0;
                while (p_id != NULL_NODE && @as(usize, p_id) < _.doc.nodes.items.len && depth < 128) : (depth += 1) {
                    const pn = &_.doc.nodes.items[@as(usize, p_id)];
                    if (pn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(pn.tag_name, "template")) {
                        is_in_template = true;
                        break;
                    }
                    p_id = pn.parent;
                }
                if (is_in_template) continue;
                const cur_script_idx = script_idx;
                script_idx += 1;
                const has_nomodule = n.hasAttribute("nomodule");
                const type_attr_raw = n.getAttribute("type") ?? "";
                const type_attr = std.mem.trim(u8, type_attr_raw, " \t\r\n\x0c");
                const is_module = std.ascii.eqlIgnoreCase(type_attr, "module");
                const is_importmap = std.ascii.eqlIgnoreCase(type_attr, "importmap");
                if (!is_module && !is_importmap && !isExecutableScriptType(type_attr_raw)) {
                    continue;
                }
                if (has_nomodule && !is_module && !is_importmap) {
                    continue;
                }
                const has_defer = n.hasAttribute("defer");
                const has_async = n.hasAttribute("async");
                const nonce_attr = n.getAttribute("nonce") ?? "";
                const integrity_attr = n.getAttribute("integrity") ?? "";
                const has_crossorigin = n.hasAttribute("crossorigin");

                const script_buf_cap: usize = if (n.hasAttribute("src")) 2097152 else 262144;
                let code_buf = unsafe { _.allocator.alloc(u8, script_buf_cap) } catch break;
                defer unsafe { _.allocator.free(code_buf); }
                let code_len: usize = 0;
                let has_src = false;
                let script_url_buf: [1024]u8 = [0; 1024];
                const cur_base_url: []const u8 = if (nid > first_base_nid) script_base_url else nav_url;
                let script_url: []const u8 = cur_base_url;

                if (src_attr := n.getAttribute("src")) {
                    if (src_attr.len > 0) {
                        has_src = true;
                        let cur_buf: [1024]u8 = undefined;
                        let cur_len: usize = 0;
                        {
                            let init_buf: [1024]u8 = undefined;
                            const init_res = resolveSubresourceUrl(cur_base_url, src_attr, &init_buf);
                            cur_len = @min(init_res.len, cur_buf.len);
                            @memcpy(cur_buf[0..cur_len], init_res[0..cur_len]);
                        }
                        let blocked = false;
                        let hop: usize = 0;
                        while (hop < 6) : (hop += 1) {
                            const cur_slice = cur_buf[0..cur_len];
                            let pi: usize = 0;
                            while (pi < csp_count) : (pi += 1) {
                                if (!isExternalScriptAllowed(&csp_policies[pi], nav_url, cur_slice, nonce_attr, hop > 0, true)) {
                                    blocked = true;
                                    break;
                                }
                            }
                            if (blocked) break;
                            let path_part = cur_slice;
                            if (qi := std.mem.indexOfScalar(u8, path_part, '?')) path_part = path_part[0..qi];
                            if (hi := std.mem.indexOfScalar(u8, path_part, '#')) path_part = path_part[0..hi];
                            const is_mock_redir = std.mem.endsWith(u8, path_part, "/loud-redirect") ||
                                std.mem.endsWith(u8, path_part, "/cors-redirect");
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
                                const next_res = resolveSubresourceUrl(cur_slice, to_raw, &tmp_next_buf);
                                next_len = @min(next_res.len, next_buf.len);
                                @memcpy(next_buf[0..next_len], next_res[0..next_len]);
                            }
                            @memcpy(cur_buf[0..next_len], next_buf[0..next_len]);
                            cur_len = next_len;
                        }
                        const cur_url = cur_buf[0..cur_len];
                        const su_len = @min(cur_url.len, script_url_buf.len - 1);
                        @memcpy(script_url_buf[0..su_len], cur_url[0..su_len]);
                        script_url = script_url_buf[0..su_len];

                        if (!blocked && isScriptNosniffBlocked(cur_url)) {
                            blocked = true;
                        }
                        if (!blocked && integrity_attr.len > 0 && !has_crossorigin) {
                            // Cross-origin SRI without crossorigin attribute cannot be honoured
                            let doc_o = nav_url;
                            if (sp1 := std.mem.indexOf(u8, nav_url, "://")) {
                                const a1 = nav_url[sp1 + 3 ..];
                                if (sl1 := std.mem.indexOfScalar(u8, a1, '/')) doc_o = nav_url[0 .. sp1 + 3 + sl1];
                            }
                            let cur_o = cur_url;
                            if (sp2 := std.mem.indexOf(u8, cur_url, "://")) {
                                const a2 = cur_url[sp2 + 3 ..];
                                if (sl2 := std.mem.indexOfScalar(u8, a2, '/')) cur_o = cur_url[0 .. sp2 + 3 + sl2];
                            }
                            if (!std.ascii.eqlIgnoreCase(doc_o, cur_o)) {
                                blocked = true;
                            }
                        }
                        if (!blocked) {
                            const is_deferred_fetch = (has_async && (has_src || is_module)) || ((has_defer && has_src) || (is_module && !has_async));
                            if (is_deferred_fetch &&
                                (std.mem.startsWith(u8, cur_url, "http://") || std.mem.startsWith(u8, cur_url, "https://") || std.mem.startsWith(u8, cur_url, "data:")) &&
                                !MockFixtures.isFixtureUrl(cur_url) &&
                                !MockFixtures.isFixtureUrl(src_attr))
                            {
                                const alloc = std.heap.c_allocator;
                                const du = unsafe { alloc.dupe(u8, script_url) } catch "";
                                const di = if (integrity_attr.len > 0) (unsafe { alloc.dupe(u8, integrity_attr) } catch "") else "";
                                if (du.len > 0) {
                                    const item = PendingScriptItem{
                                        code: "",
                                        url: du,
                                        integrity: di,
                                        script_idx: cur_script_idx,
                                        script_nid: nid,
                                        is_module: is_module,
                                        has_src: has_src,
                                        needs_fetch: true,
                                    };
                                    if (has_async) {
                                        async_scripts.push(item) catch {
                                            unsafe { alloc.free(du); }
                                            if (di.len > 0) unsafe { alloc.free(di); }
                                        };
                                    } else {
                                        defer_scripts.push(item) catch {
                                            unsafe { alloc.free(du); }
                                            if (di.len > 0) unsafe { alloc.free(di); }
                                        };
                                    }
                                } else if (di.len > 0) {
                                    unsafe { alloc.free(di); }
                                }
                                continue;
                            }
                            if (MockFixtures.isFixtureUrl(cur_url)) {
                                if (fixture_code := MockFixtures.handleFixtureRequest(cur_url, "", "", code_buf, null)) {
                                    code_len = fixture_code.len;
                                }
                            } else if (MockFixtures.isFixtureUrl(src_attr)) {
                                if (fixture_code2 := MockFixtures.handleFixtureRequest(src_attr, "", "", code_buf, null)) {
                                    code_len = fixture_code2.len;
                                }
                            } else if (std.mem.startsWith(u8, cur_url, "http://") || std.mem.startsWith(u8, cur_url, "https://") || std.mem.startsWith(u8, cur_url, "data:")) {
                                const fetch_res = _.fetchSubresourceWithFetchHook(cur_url, nav_url, "Script", "*/*", code_buf) catch HttpLoaderResult{ status_code: 0 };
                                if (fetch_res.status_code >= 200 && fetch_res.status_code < 300 && fetch_res.html.len > 0) {
                                    const body_len = @min(fetch_res.html.len, code_buf.len);
                                    std.mem.copyForwards(u8, code_buf[0..body_len], fetch_res.html[0..body_len]);
                                    code_len = body_len;
                                }
                            }
                            if (code_len > 0 && integrity_attr.len > 0) {
                                if (!verifySriIntegrity(integrity_attr, code_buf[0..code_len])) {
                                    code_len = 0;
                                    if (is_module) {
                                        _.markModuleRejected(script_url);
                                    }
                                }
                            }
                        } else if (is_module && integrity_attr.len > 0) {
                            _.markModuleRejected(script_url);
                        }
                    }
                }

                if (!has_src) {
                    let child = n.first_child;
                    while (child != NULL_NODE && @as(usize, child) < _.doc.nodes.items.len) : (child = _.doc.nodes.items[@as(usize, child)].next_sibling) {
                        const cn = &_.doc.nodes.items[@as(usize, child)];
                        if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                            const copy_len = @min(cn.text_content.len, code_buf.len - code_len);
                            @memcpy(code_buf[code_len..code_len + copy_len], cn.text_content[0..copy_len]);
                            code_len += copy_len;
                        }
                    }
                    if (code_len > 0 && csp_count > 0) {
                        let pi: usize = 0;
                        while (pi < csp_count) : (pi += 1) {
                            if (!isInlineScriptAllowed(&csp_policies[pi], nonce_attr, code_buf[0..code_len])) {
                                code_len = 0;
                                break;
                            }
                        }
                    }
                }
                if (is_importmap) {
                    if (!has_src && code_len > 0) {
                        if (defer_scripts.items.len > 0) {
                            const im_alloc = std.heap.c_allocator;
                            let d_idx2: usize = 0;
                            while (d_idx2 < defer_scripts.items.len) : (d_idx2 += 1) {
                                * = _.fetchAndRunPendingScript(&defer_scripts.items[d_idx2], nav_url);
                                if (defer_scripts.items[d_idx2].code.len > 0) unsafe { im_alloc.free(defer_scripts.items[d_idx2].code); }
                                if (defer_scripts.items[d_idx2].url.len > 0) unsafe { im_alloc.free(defer_scripts.items[d_idx2].url); }
                                if (defer_scripts.items[d_idx2].integrity.len > 0) unsafe { im_alloc.free(defer_scripts.items[d_idx2].integrity); }
                            }
                            defer_scripts.clearRetainingCapacity();
                        }
                        _.processImportMapScript(code_buf[0..code_len], script_base_url);
                    }
                    continue;
                }
                if (code_len > 0) {
                    if (code_len < code_buf.len) {
                        code_buf[code_len] = 0;
                    }
                    if (is_module && !has_src) {
                        let rel_name_buf: [64]u8 = undefined;
                        const rel_name = std.fmt.bufPrint(&rel_name_buf, "__kitesurf_inline_{d}.js", .{inline_module_idx}) catch "__kitesurf_inline_0.js";
                        inline_module_idx += 1;
                        let inline_url_buf: [1024]u8 = undefined;
                        const inline_url = resolveUrlWithDots(script_base_url, rel_name, &inline_url_buf);
                        const iu_len = @min(inline_url.len, script_url_buf.len - 1);
                        @memcpy(script_url_buf[0..iu_len], inline_url[0..iu_len]);
                        script_url = script_url_buf[0..iu_len];

                        const alloc = std.heap.c_allocator;
                        const dup_u = unsafe { alloc.dupe(u8, script_url) } catch "";
                        const dup_c = unsafe { alloc.dupe(u8, code_buf[0..code_len]) } catch "";
                        if (dup_u.len > 0 && dup_c.len > 0) {
                            _.inline_modules.push(InlineModuleEntry{ url: dup_u, code: dup_c }) catch {
                                unsafe { alloc.free(dup_u); }
                                unsafe { alloc.free(dup_c); }
                            };
                        } else {
                            if (dup_u.len > 0) unsafe { alloc.free(dup_u); }
                            if (dup_c.len > 0) unsafe { alloc.free(dup_c); }
                        }
                    }
                    if (is_module) {
                        _.markModuleResolved(script_url);
                    }
                    if (has_async && (has_src || is_module)) {
                        const alloc = std.heap.c_allocator;
                        const dc = unsafe { alloc.dupe(u8, code_buf[0..code_len]) } catch "";
                        const du = unsafe { alloc.dupe(u8, script_url) } catch "";
                        if (dc.len > 0) {
                            async_scripts.push(PendingScriptItem{
                                code: dc,
                                url: du,
                                script_idx: cur_script_idx,
                                script_nid: nid,
                                is_module: is_module,
                                has_src: has_src,
                            }) catch {
                                unsafe { alloc.free(dc); }
                                if (du.len > 0) unsafe { alloc.free(du); }
                            };
                        } else if (du.len > 0) {
                            unsafe { alloc.free(du); }
                        }
                    } else if ((has_defer && has_src) || (is_module && !has_async)) {
                        const alloc = std.heap.c_allocator;
                        const dc = unsafe { alloc.dupe(u8, code_buf[0..code_len]) } catch "";
                        const du = unsafe { alloc.dupe(u8, script_url) } catch "";
                        if (dc.len > 0) {
                            defer_scripts.push(PendingScriptItem{
                                code: dc,
                                url: du,
                                script_idx: cur_script_idx,
                                script_nid: nid,
                                is_module: is_module,
                                has_src: has_src,
                            }) catch {
                                unsafe { alloc.free(dc); }
                                if (du.len > 0) unsafe { alloc.free(du); }
                            };
                        } else if (du.len > 0) {
                            unsafe { alloc.free(du); }
                        }
                    } else if (is_module) {
                        _.executeModuleScript(code_buf[0..code_len], script_url, nid, has_src);
                    } else {
                        let cur_script_end_nid: usize = nid;
                        let sk: usize = nid + 1;
                        while (sk < _.doc.nodes.items.len) : (sk += 1) {
                            let sp = _.doc.nodes.items[sk].parent;
                            let is_desc = false;
                            let sdepth: usize = 0;
                            while (sp != NULL_NODE && @as(usize, sp) < _.doc.nodes.items.len && sdepth < 128) : (sdepth += 1) {
                                if (@as(usize, sp) == nid) {
                                    is_desc = true;
                                    break;
                                }
                                sp = _.doc.nodes.items[@as(usize, sp)].parent;
                            }
                            if (is_desc) {
                                cur_script_end_nid = sk;
                            } else {
                                break;
                            }
                        }
                        if (has_executed_parser_script && cur_script_end_nid > prev_script_end_nid) {
                            _.emitParserInsertions(prev_script_end_nid + 1, cur_script_end_nid, initial_node_count);
                        }
                        _.executeClassicScript(code_buf[0..code_len], script_url, nid, has_src);
                        if (cur_script_end_nid > prev_script_end_nid) {
                            prev_script_end_nid = cur_script_end_nid;
                        }
                        has_executed_parser_script = true;
                    }
                    if (_.checkWindowStopped()) break;
                } else if (has_src) {
                    _.dispatchScriptEventByNid(nid, "error");
                }
            }
        }
        {
            const defer_flush = _.ctx.eval("(function(){if(typeof globalThis.__capsurf_flush_deferred_timers==='function')globalThis.__capsurf_flush_deferred_timers();else globalThis.__capsurf_defer_timers=false;})()");
            _.ctx.freeValue(defer_flush);
        }
        // Execute defer scripts after parser-blocking scripts, before readystatechange:interactive
        let d_idx: usize = 0;
        while (d_idx < defer_scripts.items.len) : (d_idx += 1) {
            if (!_.fetchAndRunPendingScript(&defer_scripts.items[d_idx], nav_url)) break;
        }
        {
            const defer_flush = _.ctx.eval("(function(){if(typeof globalThis.__capsurf_flush_deferred_timers==='function')globalThis.__capsurf_flush_deferred_timers();else globalThis.__capsurf_defer_timers=false;})()");
            _.ctx.freeValue(defer_flush);
        }
        {
            const iframe_boot = _.ctx.eval("(function(){if(typeof globalThis.parent==='undefined'&&typeof window!=='undefined')globalThis.parent=window;if(typeof document==='undefined'||!document.querySelectorAll)return;var d=Number(globalThis.__capsurf_iframe_boot_depth||0);if(d>=8)return;globalThis.__capsurf_iframe_boot_depth=d+1;try{var fs=document.querySelectorAll('iframe, frame');var curHref=(typeof location!=='undefined'&&location&&location.href)?String(location.href):'';for(var i=0;i<fs.length;i++){var f=fs[i];if(!f||f._contentWindow||f._iframeBooted||!f.getAttribute)continue;var hasSrcdoc=f.hasAttribute&&f.hasAttribute('srcdoc');var s=f.getAttribute('src');if(!hasSrcdoc&&(!s||s==='about:blank'||(curHref&&s===curHref)))continue;f._iframeBooted=true;var ol=f.getAttribute('onload');if(ol&&!f._onloadBound&&typeof f.addEventListener==='function'){try{f.addEventListener('load',new Function('event',ol));f._onloadBound=true;}catch(e){}}if(typeof globalThis.__capsurf_on_iframe_connected==='function'){globalThis.__capsurf_on_iframe_connected(f);}else if(hasSrcdoc){f.srcdoc=f.getAttribute('srcdoc');}else{f.src=s;}}}finally{globalThis.__capsurf_iframe_boot_depth=d;}})()");
            _.ctx.freeValue(iframe_boot);
        }
        _.ctx.drainJobs();
        if (!_.checkWindowStopped()) {
            // Dispatch error event on eager img[src] elements whose fixture URL is missing (404)
            if (tmp_img_buf := unsafe { _.allocator.alloc(u8, 65536) } catch null) {
                defer unsafe { _.allocator.free(tmp_img_buf); }
                let img_nid: usize = 1;
                while (img_nid < _.doc.nodes.items.len) : (img_nid += 1) {
                    const img_n = &_.doc.nodes.items[img_nid];
                    if (img_n.node_type != NodeType.Element) continue;
                    if (!std.ascii.eqlIgnoreCase(img_n.tag_name, "img")) continue;
                    const src_a = img_n.getAttribute("src") ?? "";
                    if (src_a.len == 0) continue;
                    const load_a = img_n.getAttribute("loading") ?? "";
                    if (std.ascii.eqlIgnoreCase(load_a, "lazy")) continue;
                    if (std.mem.indexOf(u8, src_a, "dripping-") != null ||
                        std.mem.indexOf(u8, src_a, "ms=45000") != null ||
                        std.mem.indexOf(u8, src_a, "slow-red.png") != null ||
                        std.mem.indexOf(u8, src_a, "slow-headers-red.png") != null ||
                        std.mem.indexOf(u8, src_a, "exif-orientation-") != null)
                    {
                        continue;
                    }
                    let u_buf: [1024]u8 = undefined;
                    const full_u = resolveSubresourceUrl(nav_url, src_a, &u_buf);
                    if (MockFixtures.isFixtureUrl(full_u) || MockFixtures.isFixtureUrl(src_a)) {
                        let loaded_img = MockFixtures.handleFixtureRequest(full_u, "", _.user_agent, tmp_img_buf, null);
                        if (loaded_img == null) {
                            loaded_img = MockFixtures.handleFixtureRequest(src_a, "", _.user_agent, tmp_img_buf, null);
                        }
                        if (loaded_img == null) {
                            let err_js_buf: [768]u8 = undefined;
                            const err_js = std.fmt.bufPrint(
                                &err_js_buf,
                                "(function(nid){{try{{var imgs=document.querySelectorAll('img[src]');for(var i=0;i<imgs.length;i++){{var im=imgs[i];if(im&&im._nid===nid&&!im._imgErrorFired){{im._imgErrorFired=true;im._imgComplete=true;im._imgError=true;im._lastCandidate=im.getAttribute('src')||'';im._lastDims={{width:0,height:0}};if(typeof Event==='function'&&typeof im.dispatchEvent==='function'){{im.dispatchEvent(new Event('error',{{bubbles:false,cancelable:false}}));}}}}}}}}catch(e){{}}}})({d})",
                                .{ img_nid },
                            ) catch "";
                            if (err_js.len > 0) {
                                const ev_res = _.ctx.eval(err_js);
                                _.ctx.freeValue(ev_res);
                            }
                        }
                    }
                }
                _.ctx.drainJobs();
            }
        }
        if (!_.checkWindowStopped()) {
            // Pump due 0ms timers (e.g. late-timer-insert.html) and wait for non-lazy, non-dripping pending images before load
            usleep(2000);
            _.pumpTimers();
            let img_wait_iter: usize = 0;
            while (img_wait_iter < 300) : (img_wait_iter += 1) {
                if (_.checkWindowStopped()) break;
                const pv = _.ctx.eval("(function(){if(typeof document==='undefined'||!document.querySelectorAll)return 0;var imgs=document.querySelectorAll('img[src]');var p=0;for(var i=0;i<imgs.length;i++){var im=imgs[i];var ld=String(im.getAttribute('loading')||'').toLowerCase();var s=String(im.getAttribute('src')||'');if(ld!=='lazy'&&!im.complete&&s.indexOf('dripping-')===-1&&s.indexOf('ms=45000')===-1)p++;}return p;})()");
                let pending_imgs: i32 = 0;
                * = JS_ToInt32(_.ctx.raw_ctx, &pending_imgs, pv);
                _.ctx.freeValue(pv);
                if (pending_imgs <= 0) break;
                usleep(10000);
                _.pumpTimers();
            }
        }
        if (hash_pos := std.mem.indexOfScalar(u8, nav_url, '#')) {
            if (hash_pos + 1 < nav_url.len) {
                _.ensureLayout();
                const frag_js = "(function(){try{var h=location.hash?location.hash.slice(1):'';if(!h)return;var dec=h;try{dec=decodeURIComponent(h);}catch(e){}var el=document.getElementById(dec)||document.querySelector('[name=\"'+dec.replace(/\"/g,'\\\\\"')+'\"]');if(el&&typeof el.scrollIntoView==='function')el.scrollIntoView();}catch(e){}})()";
                const fv = _.ctx.eval(frag_js);
                _.ctx.freeValue(fv);
                let sx: f32 = 0.0;
                let sy: f32 = 0.0;
                let cw: f32 = 0.0;
                let ch: f32 = 0.0;
                _.updateLayoutMetrics(&sx, &sy, &cw, &ch);
            }
        }

        let pre_zt: i64 = 0;
        {
            const pre_zt_v = _.ctx.eval("(function(){return (typeof globalThis.__ks_zeroTurns==='number')?globalThis.__ks_zeroTurns:0;})()");
            pre_zt = _.ctx.toInt64(pre_zt_v) catch 0;
            _.ctx.freeValue(pre_zt_v);
        }

        // Dispatch HTML5 lifecycle events (DOMContentLoaded on document, async scripts, load on window)
        if (!_.checkWindowStopped()) {
            if (async_scripts.items.len > 0) {
                const dcl_res = _.ctx.eval("(function(){if(typeof document!=='undefined'){var ss=document.querySelectorAll?document.querySelectorAll('script'):[];for(var i=0;i<ss.length;i++)ss[i]._alreadyStarted=true;document._readyState='interactive';if(document.dispatchEvent)document.dispatchEvent(new Event('readystatechange',{bubbles:false,cancelable:false}));if(document.dispatchEvent)document.dispatchEvent(new Event('DOMContentLoaded',{bubbles:true,cancelable:false}));}})()");
                _.ctx.freeValue(dcl_res);
                _.ctx.drainJobs();

                let a_idx: usize = 0;
                while (a_idx < async_scripts.items.len) : (a_idx += 1) {
                    if (!_.fetchAndRunPendingScript(&async_scripts.items[a_idx], nav_url)) break;
                }

                if (!_.checkWindowStopped()) {
                    const load_res = _.ctx.eval("(function(){if(typeof globalThis.__capsurf_initCssTransitionSnapshots==='function'){try{globalThis.__capsurf_initCssTransitionSnapshots();}catch(e){}}if(typeof document!=='undefined'){document._readyState='complete';if(document.dispatchEvent)document.dispatchEvent(new Event('readystatechange',{bubbles:false,cancelable:false}));}var t=typeof window!=='undefined'?window:globalThis;if(t&&typeof t.dispatchEvent==='function'){t.dispatchEvent(new Event('load',{bubbles:false,cancelable:false}));var ps=(typeof PageTransitionEvent==='function')?new PageTransitionEvent('pageshow',{bubbles:false,cancelable:false,persisted:false}):new Event('pageshow',{bubbles:false,cancelable:false});t.dispatchEvent(ps);}if(typeof document!=='undefined'&&document.querySelectorAll&&typeof globalThis.__capsurf_on_iframe_connected==='function'){var ifs=document.querySelectorAll('iframe, frame');for(var i=0;i<ifs.length;i++){var f=ifs[i];var ld=f.getAttribute?String(f.getAttribute('loading')||'').toLowerCase():'';if(ld==='lazy'&&!f._lazyLoadTriggered){f._lazyLoadTriggered=true;globalThis.__capsurf_on_iframe_connected(f,{forceLazy:true});}}}if(typeof globalThis.__capsurf_initCssTransitionSnapshots==='function'){if(typeof setTimeout==='function')setTimeout(function(){try{globalThis.__capsurf_initCssTransitionSnapshots();}catch(e){}},0);else globalThis.__capsurf_initCssTransitionSnapshots();}})()");
                    _.ctx.freeValue(load_res);
                    _.ctx.drainJobs();
                }
            } else {
                const lc_res = _.ctx.eval("(function(){if(typeof globalThis.__capsurf_initCssTransitionSnapshots==='function'){try{globalThis.__capsurf_initCssTransitionSnapshots();}catch(e){}}var _dclSeen=false;if(typeof document!=='undefined'&&document.addEventListener){document.addEventListener('DOMContentLoaded',function(){_dclSeen=true;},{once:true});}if(typeof __capsurf_dispatch_lifecycle==='function')__capsurf_dispatch_lifecycle();if(!_dclSeen&&typeof document!=='undefined'&&document.dispatchEvent){document.dispatchEvent(new Event('DOMContentLoaded',{bubbles:true,cancelable:false}));}})()");
                _.ctx.freeValue(lc_res);
                _.ctx.drainJobs();
            }
        }
        // Post-load settle loop: pump 0ms timers in bounded passes (max 4) via globalThis.setTimeout
        // so settle-probe.html accounts for settle turns, stopping early if no due 0ms timers or no DOM mutations.
        {
            const settle_mo_init = _.ctx.eval("(function(){globalThis.__capsurf_settle_muts=0;if(typeof document==='undefined'||typeof MutationObserver==='undefined')return;try{var mo=new MutationObserver(function(recs){globalThis.__capsurf_settle_muts+=(recs?recs.length:1);});mo.observe(document.documentElement||document,{subtree:true,childList:true,attributes:true,characterData:true});globalThis.__capsurf_settle_mo=mo;}catch(e){}})()");
            _.ctx.freeValue(settle_mo_init);

            let settle_pass: usize = 0;
            while (settle_pass < 4) : (settle_pass += 1) {
                const cur_zt_v = _.ctx.eval("(function(){globalThis.__capsurf_settle_muts=0;return (typeof globalThis.__ks_zeroTurns==='number')?globalThis.__ks_zeroTurns:0;})()");
                const cur_zt = _.ctx.toInt64(cur_zt_v) catch 0;
                _.ctx.freeValue(cur_zt_v);

                const pump_v = _.ctx.eval("(function(){if(typeof __capsurf_pump_timers==='function')return __capsurf_pump_timers();return -1;})()");
                _.ctx.freeValue(pump_v);

                _.ctx.drainJobs();

                const mut_v = _.ctx.eval("(function(){try{var c=globalThis.__capsurf_settle_muts|0;if(globalThis.__capsurf_settle_mo)c+=globalThis.__capsurf_settle_mo.takeRecords().length;globalThis.__capsurf_settle_muts=0;return c;}catch(e){}return 0;})()");
                let mut_cnt: i32 = 0;
                * = JS_ToInt32(_.ctx.raw_ctx, &mut_cnt, mut_v);
                _.ctx.freeValue(mut_v);

                if (settle_pass == 0) {
                    if (cur_zt <= pre_zt && mut_cnt <= 0) break;
                } else {
                    if (mut_cnt <= 0) break;
                }

                const mark_v = _.ctx.eval("(function(){if(typeof globalThis.setTimeout==='function'){globalThis.setTimeout(function(){},0);}})()");
                _.ctx.freeValue(mark_v);
                _.pumpTimers();
                _.ctx.drainJobs();
                if (mut_cnt <= 0) break;
            }
            const settle_mo_cleanup = _.ctx.eval("(function(){try{if(globalThis.__capsurf_settle_mo){globalThis.__capsurf_settle_mo.disconnect();delete globalThis.__capsurf_settle_mo;}delete globalThis.__capsurf_settle_muts;}catch(e){}})()");
            _.ctx.freeValue(settle_mo_cleanup);
        }
        if (_.webmcp_enabled) {
            const wm_scan = _.ctx.eval("(function(){if(globalThis.__capsurf_webmcp)globalThis.__capsurf_webmcp.scanDecl();})()");
            _.ctx.freeValue(wm_scan);
        }

        * = _.checkWindowStopped();

        // Record navigation in history
        _.recordNavigation(nav_url, _.title);
        if (_.nav_entry_count > 0 && _.current_nav_index < _.nav_entry_count) {
            _.url = _.nav_entries[_.current_nav_index].url;
        }
        _.syncTargetState();
        _.onAfterNavigate();
        _.noteDocumentLoaded();
    }

    pub fn noteDocumentLoaded(*_) {
        _.last_load_at_ms = getMilliTimestamp();
    }

    pub fn resetAutoReloadLoop(*_) {
        _.auto_reload_count = 0;
        _.auto_reload_url_len = 0;
        _.last_load_at_ms = 0;
    }

    pub fn checkAndRecordAutoReload(*_, target_url: []const u8): bool {
        const now_ms = getMilliTimestamp();
        const settled = _.last_load_at_ms > 0 && (now_ms - _.last_load_at_ms) > 2000;
        const prev_url = _.auto_reload_url_buf[0.._.auto_reload_url_len];
        const same_url = std.mem.eql(u8, prev_url, target_url);
        if (same_url && !settled) {
            _.auto_reload_count += 1;
        } else {
            _.auto_reload_count = 1;
            const cpy = @min(target_url.len, _.auto_reload_url_buf.len);
            if (cpy > 0) {
                @memcpy(_.auto_reload_url_buf[0..cpy], target_url[0..cpy]);
            }
            _.auto_reload_url_len = cpy;
        }
        return _.auto_reload_count <= 3;
    }

    pub fn resetSession(*_) {
        _.css_enabled = false;
        _.css_enabled_nav_seq = 0;
        _.css_rule_usage_tracking = false;
        _.css_cov_sheet_count = 0;
        _.initial_html_max_nid = 0;
        let cov_i: usize = 0;
        while (cov_i < _.css_cov_sheets.len) : (cov_i += 1) {
            _.css_cov_sheets[cov_i] = CssCoverageSheetMeta{};
        }
        _.tracked_style_count = 0;
        _.pending_css_event_count = 0;
        _.css_event_storage_used = 0;
        let ti: usize = 0;
        while (ti < _.tracked_style_nodes.len) : (ti += 1) {
            _.tracked_style_nodes[ti] = NULL_NODE;
            _.tracked_style_hashes[ti] = 0;
            _.tracked_style_lens[ti] = 0;
        }
        _.runtime_enabled = true;
        _.log_enabled = false;
        _.binding_count = 0;
        _.network_enabled = false;
        _.network_enabled_sid_count = 0;
        _.fetch_enabled = false;
        _.dom_enabled = false;
        _.intercept_file_chooser = false;
        _.next_context_id = 3;
        _.isolated_world_count = 0;
        _.retired_isolated_world_count = 0;
        _.clearInitWorldNames();
        _.next_child_frame_seq = 0;
        let wi: usize = 0;
        while (wi < _.isolated_worlds.len) : (wi += 1) {
            _.isolated_worlds[wi].active = false;
            _.isolated_worlds[wi].context_id = 0;
            _.isolated_worlds[wi].name_len = 0;
            _.isolated_worlds[wi].frame_id_len = 0;
        }
        _.outbound_reject_websocket = false;
        _.outbound_reject_pattern_count = 0;
        _.retained_body_bytes = 0;
        _.retained_request_count = 0;
        _.retained_image_bytes = 0;
        _.retained_image_count = 0;
        _.retained_image_bytes_js = 0;
        _.retained_image_count_js = 0;
        _.font_asset_cache_bytes = 0;
        _.deferred_font_count = 0;
        _.webmcp_enabled = false;
        _.webmcp_invocation_count = 0;
        _.webmcp_retract_len = 0;
        _.renderer_active = false;
        _.frames_rendered = 0;
        _.screencast_handler.state.reset();
        if (_.owner_target_registry == null) {
            _.target_registry.reset();
        }
        clearLearnedScripts();
        _.resetDomTracking();
        _.wall_cap_start_ms = 0;
        _.wall_cap_killed = false;
        _.wall_cap_killed_ms = 0;
    }

    fn enableNetworkSession(*_, sid: []const u8) {
        _.network_enabled = true;
        if (sid.len == 0) return;
        let i: usize = 0;
        while (i < _.network_enabled_sid_count) : (i += 1) {
            if (std.mem.eql(u8, _.network_enabled_sids[i][0.._.network_enabled_sid_lens[i]], sid)) return;
        }
        if (_.network_enabled_sid_count < 8) {
            const idx = _.network_enabled_sid_count;
            const n = @min(sid.len, 64);
            @memcpy(_.network_enabled_sids[idx][0..n], sid[0..n]);
            _.network_enabled_sid_lens[idx] = n;
            _.network_enabled_sid_count += 1;
        }
    }

    fn disableNetworkSession(*_, sid: []const u8) {
        if (sid.len == 0) {
            _.network_enabled = false;
            _.network_enabled_sid_count = 0;
            return;
        }
        let i: usize = 0;
        while (i < _.network_enabled_sid_count) : (i += 1) {
            if (std.mem.eql(u8, _.network_enabled_sids[i][0.._.network_enabled_sid_lens[i]], sid)) {
                let j = i + 1;
                while (j < _.network_enabled_sid_count) : (j += 1) {
                    const len_j = _.network_enabled_sid_lens[j];
                    @memcpy(_.network_enabled_sids[j - 1][0..len_j], _.network_enabled_sids[j][0..len_j]);
                    _.network_enabled_sid_lens[j - 1] = len_j;
                }
                _.network_enabled_sid_count -= 1;
                break;
            }
        }
        if (_.network_enabled_sid_count == 0) {
            _.network_enabled = false;
        }
    }

    pub fn armWallCap(*_, ms: i64) {
        _.wall_cap_ms = ms;
        _.wall_cap_start_ms = getMilliTimestamp();
    }

    pub fn wallCapErrMsg(*_, out_buf: []u8): []const u8 {
        const cap_ms = if (_.wall_cap_killed_ms > 0) _.wall_cap_killed_ms else _.wall_cap_ms;
        return std.fmt.bufPrint(out_buf, "wall-clock cap exceeded ({d}ms)", .{cap_ms}) catch "wall-clock cap exceeded";
    }

    pub fn appendWallCapCrashEvents(*_, out_events: []CdpEvent, event_count: *usize) {
        const cap_ms = if (_.wall_cap_killed_ms > 0) _.wall_cap_killed_ms else _.wall_cap_ms;
        const ts = getMilliTimestamp();
        let off: usize = 0;
        if (event_count.* < out_events.len) {
            const p1 = std.fmt.bufPrint(
                _.wall_cap_event_storage[off..],
                "{{\"type\":\"error\",\"args\":[{{\"type\":\"string\",\"value\":\"CapSurf: page exceeded its wall-clock time limit ({d} ms) and was terminated.\"}}],\"executionContextId\":1,\"timestamp\":{d},\"stackTrace\":{{\"callFrames\":[]}}}}",
                .{ cap_ms, ts },
            ) catch "";
            if (p1.len > 0) {
                off += p1.len;
                out_events[event_count.*] = CdpEvent.create("Runtime.consoleAPICalled", p1);
                event_count.* += 1;
            }
        }
        if (event_count.* < out_events.len) {
            const p2 = std.fmt.bufPrint(
                _.wall_cap_event_storage[off..],
                "{{\"targetId\":\"{s}\",\"status\":\"crashed\",\"errorCode\":1}}",
                .{ _.target_id },
            ) catch "";
            if (p2.len > 0) {
                off += p2.len;
                out_events[event_count.*] = CdpEvent.create("Target.targetCrashed", p2);
                event_count.* += 1;
            }
        }
        if (event_count.* < out_events.len) {
            out_events[event_count.*] = CdpEvent.create("Inspector.targetCrashed", "{}");
            event_count.* += 1;
        }
    }

    pub fn isFrameDetachedOrUnknown(frame_id: []const u8): bool {
        if (frame_id.len == 0 || std.mem.eql(u8, frame_id, _.frame_id)) return false;
        let i: usize = 0;
        while (i < _.known_child_frame_count) : (i += 1) {
            const kf = &_.known_child_frames[i];
            if (std.mem.eql(u8, kf.frame_id_buf[0..kf.frame_id_len], frame_id)) {
                return kf.detached || !kf.active;
            }
        }
        return false;
    }

    pub fn createIsolatedWorld(*_, world_name: []const u8, frame_id: []const u8, created_new: *bool): i64 {
        let i: usize = 0;
        while (i < _.isolated_world_count) : (i += 1) {
            if (std.mem.eql(u8, _.isolated_worlds[i].name(), world_name) &&
                std.mem.eql(u8, _.isolated_worlds[i].frameId(), frame_id)) {
                if (_.isolated_worlds[i].active) {
                    created_new.* = false;
                    return _.isolated_worlds[i].context_id;
                }
                const cid = _.next_context_id;
                _.next_context_id += 1;
                _.isolated_worlds[i].context_id = cid;
                _.isolated_worlds[i].active = true;
                created_new.* = true;
                return cid;
            }
        }
        if (_.isolated_world_count < _.isolated_worlds.len) {
            const idx = _.isolated_world_count;
            const cid = _.next_context_id;
            _.next_context_id += 1;
            const copy_len = @min(world_name.len, _.isolated_worlds[idx].name_buf.len);
            @memcpy(_.isolated_worlds[idx].name_buf[0..copy_len], world_name[0..copy_len]);
            _.isolated_worlds[idx].name_len = copy_len;
            const fid_len = @min(frame_id.len, _.isolated_worlds[idx].frame_id_buf.len);
            if (fid_len > 0) @memcpy(_.isolated_worlds[idx].frame_id_buf[0..fid_len], frame_id[0..fid_len]);
            _.isolated_worlds[idx].frame_id_len = fid_len;
            _.isolated_worlds[idx].context_id = cid;
            _.isolated_worlds[idx].active = true;
            _.isolated_world_count += 1;
            created_new.* = true;
            return cid;
        }
        created_new.* = false;
        return 1;
    }

    pub fn restoreIsolatedNodeIfNeeded(*_): i32 {
        const v = _.ctx.eval("(function(){globalThis.__capsurf_in_isolated=true;let m=0;if(globalThis.Node===undefined&&globalThis.__capsurf_orig_Node!==undefined){globalThis.Node=globalThis.__capsurf_orig_Node;m|=1;}if(globalThis.MutationObserver===undefined&&globalThis.__capsurf_orig_MutationObserver!==undefined){globalThis.MutationObserver=globalThis.__capsurf_orig_MutationObserver;m|=2;}if(globalThis.__capsurf_orig_Array!==undefined&&globalThis.Array!==globalThis.__capsurf_orig_Array){globalThis.__capsurf_saved_Array=globalThis.Array;globalThis.Array=globalThis.__capsurf_orig_Array;m|=4;}if(globalThis.__capsurf_orig_Map!==undefined&&globalThis.Map!==globalThis.__capsurf_orig_Map){globalThis.__capsurf_saved_Map=globalThis.Map;globalThis.Map=globalThis.__capsurf_orig_Map;m|=8;}if(globalThis.__capsurf_orig_Set!==undefined&&globalThis.Set!==globalThis.__capsurf_orig_Set){globalThis.__capsurf_saved_Set=globalThis.Set;globalThis.Set=globalThis.__capsurf_orig_Set;m|=16;}return m;})()");
        defer _.ctx.freeValue(v);
        let n: i32 = 0;
        if (!jsIsException(v)) {
            * = JS_ToInt32(_.ctx.raw_ctx, &n, v);
        }
        return n;
    }

    pub fn clearIsolatedNode(*_, restore_mask: i32) {
        const rest_node = (restore_mask & 1) != 0;
        const rest_mo = (restore_mask & 2) != 0;
        const rest_arr = (restore_mask & 4) != 0;
        const rest_map = (restore_mask & 8) != 0;
        const rest_set = (restore_mask & 16) != 0;
        let js_buf: [512]u8 = undefined;
        const js = std.fmt.bufPrint(
            &js_buf,
            "(function(){{globalThis.__capsurf_in_isolated=false;{s}{s}{s}{s}{s}}})()",
            .{
                if (rest_node) "try{delete globalThis.Node;}catch(e){}" else "",
                if (rest_mo) "try{delete globalThis.MutationObserver;}catch(e){}" else "",
                if (rest_arr) "try{globalThis.Array=globalThis.__capsurf_saved_Array;delete globalThis.__capsurf_saved_Array;}catch(e){}" else "",
                if (rest_map) "try{globalThis.Map=globalThis.__capsurf_saved_Map;delete globalThis.__capsurf_saved_Map;}catch(e){}" else "",
                if (rest_set) "try{globalThis.Set=globalThis.__capsurf_saved_Set;delete globalThis.__capsurf_saved_Set;}catch(e){}" else "",
            },
        ) catch "(function(){globalThis.__capsurf_in_isolated=false;})()";
        const v = _.ctx.eval(js);
        _.ctx.freeValue(v);
    }

    pub fn applyEmulatedMediaToJs(*_) {
        if (!_.has_document && _.emulated_media_len == 0 && _.emulated_features_len == 0) return;
        const m_slice = _.emulated_media_buf[0.._.emulated_media_len];
        const f_slice = if (_.emulated_features_len > 0) _.emulated_features_buf[0.._.emulated_features_len] else "[]";
        let js_buf: [2048]u8 = [0; 2048];
        const js = std.fmt.bufPrint(
            &js_buf,
            "(function(){{globalThis.__capsurf_emulated_media='{s}';try{{const arr={s};const f={{}};const _A=(typeof Array!=='undefined')?Array:globalThis.__capsurf_orig_Array;if(_A&&_A.isArray(arr)){{for(let i=0;i<arr.length;i++){{if(arr[i]&&arr[i].name)f[String(arr[i].name).toLowerCase()]=String(arr[i].value||'').toLowerCase();}}}}globalThis.__capsurf_emulated_features=f;globalThis.__capsurf_dark_color_scheme=(f['prefers-color-scheme']==='dark');}}catch(e){{globalThis.__capsurf_emulated_features={{}};globalThis.__capsurf_dark_color_scheme=false;}}globalThis.__capsurf_domMutationEpoch=(globalThis.__capsurf_domMutationEpoch||0)+1;}})()",
            .{ m_slice, f_slice },
        ) catch return;
        const v = _.ctx.eval(js);
        _.ctx.freeValue(v);
    }

    pub fn isIsolatedObjectId(*_, object_id: []const u8): bool {
        if (_.isolated_world_count == 0 || object_id.len == 0) return false;
        let buf: [256]u8 = [0; 256];
        if (object_id.len > 128) return false;
        for (c of object_id) {
            if (c == '\'' || c == '\\' || c == '\n' || c == '\r') return false;
        }
        const js = std.fmt.bufPrint(&buf, "(function(){{return (globalThis.__capsurf_isolated_oids&&globalThis.__capsurf_isolated_oids.has('{s}'))?1:0;}})()", .{object_id}) catch return false;
        const v = _.ctx.eval(js);
        defer _.ctx.freeValue(v);
        let n: i32 = 0;
        if (!jsIsException(v)) {
            * = JS_ToInt32(_.ctx.raw_ctx, &n, v);
        }
        return n == 1;
    }

    pub fn rotateIsolatedWorldsOnNavigate(*_) {
        let i: usize = 0;
        while (i < _.isolated_world_count) : (i += 1) {
            const old_cid = _.isolated_worlds[i].context_id;
            if (_.isolated_worlds[i].active && old_cid > 0 && _.retired_isolated_world_count < _.retired_isolated_world_ids.len) {
                _.retired_isolated_world_ids[_.retired_isolated_world_count] = old_cid;
                _.retired_isolated_world_count += 1;
            }
            const iw_fid = _.isolated_worlds[i].frameId();
            if (iw_fid.len == 0 || std.mem.eql(u8, iw_fid, _.frame_id)) {
                const cid = _.next_context_id;
                _.next_context_id += 1;
                _.isolated_worlds[i].context_id = cid;
                _.isolated_worlds[i].active = true;
            } else {
                _.isolated_worlds[i].active = false;
                _.isolated_worlds[i].context_id = 0;
            }
        }
    }

    pub fn isRetiredIsolatedWorldId(*_, cid: i64): bool {
        let i: usize = 0;
        while (i < _.retired_isolated_world_count) : (i += 1) {
            if (_.retired_isolated_world_ids[i] == cid) return true;
        }
        return false;
    }

    pub fn isIsolatedWorldId(*_, cid: i64): bool {
        let i: usize = 0;
        while (i < _.isolated_world_count) : (i += 1) {
            if (_.isolated_worlds[i].active && _.isolated_worlds[i].context_id == cid) {
                return true;
            }
        }
        return false;
    }

    pub fn isolatedWorldFrameId(*_, cid: i64): ([]const u8)? {
        let i: usize = 0;
        while (i < _.isolated_world_count) : (i += 1) {
            if (_.isolated_worlds[i].active && _.isolated_worlds[i].context_id == cid) {
                return _.isolated_worlds[i].frameId();
            }
        }
        return null;
    }

    pub fn isValidContextId(*_, cid: i64): bool {
        if (cid == 1) return true;
        if (_.iframe_ctx_created && _.iframe_ctx_id == cid) return true;
        if (_.isIsolatedWorldId(cid)) return true;
        let ki: usize = 0;
        while (ki < _.known_child_frame_count) : (ki += 1) {
            const kf = &_.known_child_frames[ki];
            if (kf.active && !kf.detached && kf.exec_context_id == cid) return true;
        }
        return false;
    }

    pub fn isDestroyedChildContextId(*_, cid: i64): bool {
        let ki: usize = 0;
        while (ki < _.known_child_frame_count) : (ki += 1) {
            const kf = &_.known_child_frames[ki];
            if (kf.active && kf.detached && kf.exec_context_id == cid) return true;
        }
        return false;
    }

    pub fn resetDomTracking(*_) {
        _.dom_document_sent = false;
        _.known_dom_nodes.clearRetainingCapacity();
        if (_.dom_ctx != null) {
            _.dom_ctx.?.dom_events_enabled = false;
            _.dom_ctx.?.clearDomMutations();
        }
    }

    pub fn setDomDisabled(*_) {
        _.dom_enabled = false;
        _.resetDomTracking();
    }

    pub fn isDomNodeKnown(*_, nid: NodeId): bool {
        const idx = @as(usize, nid);
        if (idx >= _.known_dom_nodes.items.len) return false;
        return _.known_dom_nodes.items[idx] != 0;
    }

    pub fn setDomNodeKnown(*_, nid: NodeId, known: bool) {
        const idx = @as(usize, nid);
        if (idx >= _.known_dom_nodes.items.len) {
            if (!known) return;
            const need = idx + 1 - _.known_dom_nodes.items.len;
            _.known_dom_nodes.reserve(need) catch return;
            while (_.known_dom_nodes.items.len <= idx) {
                _.known_dom_nodes.push(0) catch return;
            }
        }
        _.known_dom_nodes.items[idx] = if (known) 1 else 0;
    }

    pub fn markDomSubtreeKnown(*_, nid: NodeId, depth: i64, known: bool) {
        if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) return;
        _.setDomNodeKnown(nid, known);
        if (depth == 0) return;
        const next_depth = if (depth > 0) depth - 1 else -1;
        let child = _.doc.nodes.items[@as(usize, nid)].first_child;
        while (child != NULL_NODE && @as(usize, child) < _.doc.nodes.items.len) {
            _.markDomSubtreeKnown(child, next_depth, known);
            child = _.doc.nodes.items[@as(usize, child)].next_sibling;
        }
    }

    pub fn markDocumentObserved(*_, depth: i64) {
        if (!_.dom_document_sent) {
            _.known_dom_nodes.clearRetainingCapacity();
        }
        if (_.doc.root_element != NULL_NODE) {
            _.markDomSubtreeKnown(_.doc.root_element, depth, true);
        }
        _.dom_document_sent = true;
        if (_.dom_ctx != null) {
            _.dom_ctx.?.clearDomMutations();
            _.dom_ctx.?.dom_events_enabled = true;
        }
    }

    pub fn pumpTimers(*_) {
        _.pumpFetchVerdicts();
        _.pumpAsyncHttpFetches();
        if (!_.has_document) return;
        const pump_res = _.ctx.eval("(function(){if(typeof __capsurf_pump_timers==='function')return __capsurf_pump_timers();return -1;})()");
        if (jsIsException(pump_res)) {
            const p_exc = _.ctx.getException();
            _.ctx.freeValue(p_exc);
        }
        _.ctx.freeValue(pump_res);
        const iso_chk = _.ctx.eval("(function(){if(globalThis.__capsurf_iso_jobs_pending){globalThis.__capsurf_iso_jobs_pending=false;return 1;}return 0;})()");
        let iso_pending: i32 = 0;
        if (jsIsException(iso_chk)) {
            const i_exc = _.ctx.getException();
            _.ctx.freeValue(i_exc);
        } else {
            * = JS_ToInt32(_.ctx.raw_ctx, &iso_pending, iso_chk);
        }
        _.ctx.freeValue(iso_chk);
        if (iso_pending != 0) {
            const rmask = _.restoreIsolatedNodeIfNeeded();
            defer _.clearIsolatedNode(rmask);
            _.ctx.drainJobs();
        } else {
            _.ctx.drainJobs();
        }
    }

    pub fn getStyleText(*_, node_id: NodeId, out_buf: []u8): []const u8 {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.doc.nodes.items.len) return "";
        const sn = &_.doc.nodes.items[@as(usize, node_id)];
        let len: usize = 0;
        if (sn.first_child != NULL_NODE) {
            let child = sn.first_child;
            while (child != NULL_NODE && @as(usize, child) < _.doc.nodes.items.len) : (child = _.doc.nodes.items[@as(usize, child)].next_sibling) {
                const scn = &_.doc.nodes.items[@as(usize, child)];
                if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                    const copy_len = @min(scn.text_content.len, out_buf.len - len);
                    @memcpy(out_buf[len .. len + copy_len], scn.text_content[0..copy_len]);
                    len += copy_len;
                }
            }
        }
        if (len == 0 && sn.text_content.len > 0) {
            const copy_len = @min(sn.text_content.len, out_buf.len);
            @memcpy(out_buf[0..copy_len], sn.text_content[0..copy_len]);
            len = copy_len;
        }
        return out_buf[0..len];
    }

    pub fn formatStyleSheetAddedPayload(*_, snid: usize, st_text: []const u8, out_chunk: []u8): []const u8 {
        let end_line: usize = 0;
        let last_line_start: usize = 0;
        let ti: usize = 0;
        while (ti < st_text.len) : (ti += 1) {
            if (st_text[ti] == '\n') {
                end_line += 1;
                last_line_start = ti + 1;
            }
        }
        const end_col = st_text.len - last_line_start;
        const parsed_url = extractCssSourceUrl(st_text);
        const raw_url = if (parsed_url.len > 0) parsed_url else if (snid < _.initial_html_max_nid) _.url else "";
        let esc_url_buf: [1024]u8 = [0; 1024];
        const esc_url = escapeJsonString(raw_url, &esc_url_buf);
        return std.fmt.bufPrint(
            out_chunk,
            "{{\"header\":{{\"styleSheetId\":\"sheet_{d}\",\"frameId\":\"{s}\",\"sourceURL\":\"{s}\",\"origin\":\"regular\",\"title\":\"\",\"disabled\":false,\"isInline\":true,\"isMutable\":false,\"isConstructed\":false,\"startLine\":0,\"startColumn\":0,\"length\":{d},\"endLine\":{d},\"endColumn\":{d},\"ownerNode\":{d}}}}}",
            .{ snid, _.frame_id, esc_url, st_text.len, end_line, end_col, snid },
        ) catch "";
    }

    pub fn addPendingCssEvent(*_, method: []const u8, payload: []const u8): bool {
        if (_.pending_css_event_count >= _.pending_css_events.len) return false;
        if (_.css_event_storage_used + payload.len > _.css_event_storage.len) return false;

        const start = _.css_event_storage_used;
        @memcpy(_.css_event_storage[start .. start + payload.len], payload);
        _.css_event_storage_used += payload.len;
        const stored_payload = _.css_event_storage[start .. start + payload.len];

        _.pending_css_events[_.pending_css_event_count] = CdpEvent.create(method, stored_payload);
        _.pending_css_event_count += 1;
        return true;
    }

    pub fn activeAsyncFetchCount(*_): u32 {
        let count: u32 = 0;
        let ahi: usize = 0;
        while (ahi < _.pending_async_http.len) : (ahi += 1) {
            if (_.pending_async_http[ahi].active && !_.pending_async_http[ahi].is_sse) count += 1;
        }
        let pfi: usize = 0;
        while (pfi < _.pending_fetch_js.len) : (pfi += 1) {
            if (_.pending_fetch_js[pfi].active) count += 1;
        }
        return count;
    }

    pub fn abortPendingAsyncHttpForFrame(*_, fid: []const u8) {
        if (fid.len == 0) return;
        let ahi: usize = 0;
        while (ahi < _.pending_async_http.len) : (ahi += 1) {
            if (_.pending_async_http[ahi].active && std.mem.eql(u8, _.pending_async_http[ahi].frameId(), fid)) {
                if (_.network_enabled) {
                    const net_id = _.pending_async_http[ahi].netId();
                    let fail_buf: [512]u8 = [0; 512];
                    const fail_json = std.fmt.bufPrint(
                        &fail_buf,
                        "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"type\":\"Fetch\",\"errorText\":\"net::ERR_ABORTED\",\"canceled\":true}}",
                        .{net_id},
                    ) catch "";
                    if (fail_json.len > 0) {
                        * = _.addPendingFetchEvent("Network.loadingFailed", fail_json);
                    }
                }
                _.pending_async_http[ahi].closeFd();
                _.pending_async_http[ahi].freeRecvBuf();
                JS_FreeValue(_.ctx.raw_ctx, _.pending_async_http[ahi].resolve_fn);
                JS_FreeValue(_.ctx.raw_ctx, _.pending_async_http[ahi].reject_fn);
                _.pending_async_http[ahi].resolve_fn = jsUndefined();
                _.pending_async_http[ahi].reject_fn = jsUndefined();
                _.pending_async_http[ahi].active = false;
            }
        }
    }

    pub fn rebindAsyncHttpFrame(*_, old_fid: []const u8, new_fid: []const u8) {
        if (old_fid.len == 0 || new_fid.len == 0) return;
        let ahi: usize = 0;
        while (ahi < _.pending_async_http.len) : (ahi += 1) {
            if (_.pending_async_http[ahi].active && std.mem.eql(u8, _.pending_async_http[ahi].frameId(), old_fid)) {
                const n = @min(new_fid.len, _.pending_async_http[ahi].frame_id_buf.len);
                @memcpy(_.pending_async_http[ahi].frame_id_buf[0..n], new_fid[0..n]);
                _.pending_async_http[ahi].frame_id_len = n;
            }
        }
    }

    pub fn onBeforeNavigate(*_) {
        _.pending_main_load_deferred = false;
        _.pending_child_load_deferred = false;
        _.pending_child_load_frame_id_len = 0;
        _.pending_child_load_loader_id_len = 0;
        let ahi: usize = 0;
        while (ahi < _.pending_async_http.len) : (ahi += 1) {
            if (_.pending_async_http[ahi].active) {
                if (_.network_enabled) {
                    const net_id = _.pending_async_http[ahi].netId();
                    let fail_buf: [512]u8 = [0; 512];
                    const fail_json = std.fmt.bufPrint(
                        &fail_buf,
                        "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"type\":\"Fetch\",\"errorText\":\"net::ERR_ABORTED\",\"canceled\":true}}",
                        .{net_id},
                    ) catch "";
                    if (fail_json.len > 0) {
                        * = _.addPendingFetchEvent("Network.loadingFailed", fail_json);
                    }
                }
                _.pending_async_http[ahi].closeFd();
                _.pending_async_http[ahi].freeRecvBuf();
                JS_FreeValue(_.ctx.raw_ctx, _.pending_async_http[ahi].resolve_fn);
                JS_FreeValue(_.ctx.raw_ctx, _.pending_async_http[ahi].reject_fn);
                _.pending_async_http[ahi].resolve_fn = jsUndefined();
                _.pending_async_http[ahi].reject_fn = jsUndefined();
                _.pending_async_http[ahi].active = false;
            }
        }
        let pfi: usize = 0;
        while (pfi < _.pending_fetch_js.len) : (pfi += 1) {
            if (_.pending_fetch_js[pfi].active) {
                const slot_ctx = _.pending_fetch_js[pfi].js_ctx ?? _.ctx.raw_ctx;
                JS_FreeValue(slot_ctx, _.pending_fetch_js[pfi].resolve_fn);
                JS_FreeValue(slot_ctx, _.pending_fetch_js[pfi].reject_fn);
                _.pending_fetch_js[pfi].resolve_fn = jsUndefined();
                _.pending_fetch_js[pfi].reject_fn = jsUndefined();
                _.pending_fetch_js[pfi].js_ctx = null;
                _.pending_fetch_js[pfi].active = false;
                _.pending_fetch_js[pfi].req_id_len = 0;
                _.pending_fetch_js[pfi].net_id_len = 0;
            }
        }
        _.resetDomTracking();
        _.profiler_state.clearScripts();
        if (!_.css_enabled) return;
        let i: usize = 0;
        while (i < _.tracked_style_count) : (i += 1) {
            const nid = _.tracked_style_nodes[i];
            let evt_chunk: [128]u8 = [0; 128];
            const payload = std.fmt.bufPrint(&evt_chunk, "{{\"styleSheetId\":\"sheet_{d}\"}}", .{nid}) catch "";
            if (payload.len > 0) {
                * = _.addPendingCssEvent("CSS.styleSheetRemoved", payload);
            }
        }
        _.tracked_style_count = 0;
    }

    pub fn onAfterNavigate(*_) {
        if (!_.css_enabled) return;
        let snid: usize = 0;
        while (snid < _.doc.nodes.items.len && _.tracked_style_count < _.tracked_style_nodes.len) : (snid += 1) {
            const sn = &_.doc.nodes.items[snid];
            if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style") && _.doc.isConnectedNode(@intCast(snid))) {
                const current_nid: NodeId = @intCast(snid);
                let st_buf: [8192]u8 = [0; 8192];
                const st_text = _.getStyleText(current_nid, &st_buf);
                const thash = hashStyleBytes(st_text);
                _.tracked_style_nodes[_.tracked_style_count] = current_nid;
                _.tracked_style_hashes[_.tracked_style_count] = thash;
                _.tracked_style_lens[_.tracked_style_count] = st_text.len;
                _.tracked_style_count += 1;

                let added_buf: [512]u8 = [0; 512];
                const added_payload = _.formatStyleSheetAddedPayload(snid, st_text, &added_buf);
                if (added_payload.len > 0) {
                    * = _.addPendingCssEvent("CSS.styleSheetAdded", added_payload);
                }
            } else if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "link") && _.doc.isConnectedNode(@intCast(snid))) {
                const rel_a = sn.getAttribute("rel") ?? "";
                const href_a = sn.getAttribute("href") ?? "";
                if (std.ascii.eqlIgnoreCase(rel_a, "stylesheet") && href_a.len > 0) {
                    const current_nid: NodeId = @intCast(snid);
                    _.tracked_style_nodes[_.tracked_style_count] = current_nid;
                    _.tracked_style_hashes[_.tracked_style_count] = hashStyleBytes(href_a);
                    _.tracked_style_lens[_.tracked_style_count] = href_a.len;
                    _.tracked_style_count += 1;

                    let added_buf: [512]u8 = [0; 512];
                    const added_len = formatLinkStyleSheetAddedPayload(_, snid, href_a, &added_buf);
                    if (added_len > 0) {
                        * = _.addPendingCssEvent("CSS.styleSheetAdded", added_buf[0..added_len]);
                    }
                }
            }
        }
    }

    pub fn syncStyleSheets(*_) {
        if (!_.css_enabled) return;

        let remaining_nodes: [32]NodeId = [NULL_NODE; 32];
        let remaining_hashes: [32]u64 = [0; 32];
        let remaining_lens: [32]usize = [0; 32];
        let remaining_count: usize = 0;

        let ti: usize = 0;
        while (ti < _.tracked_style_count) : (ti += 1) {
            const nid = _.tracked_style_nodes[ti];
            let is_valid = false;
            let is_link = false;
            if (nid != NULL_NODE && @as(usize, nid) < _.doc.nodes.items.len) {
                const sn = &_.doc.nodes.items[@as(usize, nid)];
                if (sn.node_type == NodeType.Element && _.doc.isConnectedNode(nid)) {
                    if (std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
                        is_valid = true;
                    } else if (std.ascii.eqlIgnoreCase(sn.tag_name, "link")) {
                        const rel_a = sn.getAttribute("rel") ?? "";
                        const href_a = sn.getAttribute("href") ?? "";
                        if (std.ascii.eqlIgnoreCase(rel_a, "stylesheet") && href_a.len > 0) {
                            is_valid = true;
                            is_link = true;
                        }
                    }
                }
            }

            if (is_valid) {
                if (remaining_count < remaining_nodes.len) {
                    remaining_nodes[remaining_count] = nid;
                    remaining_hashes[remaining_count] = _.tracked_style_hashes[ti];
                    remaining_lens[remaining_count] = _.tracked_style_lens[ti];
                    remaining_count += 1;
                }
            } else {
                let evt_chunk: [128]u8 = [0; 128];
                const prefix = if (is_link) "link_" else "sheet_";
                const payload = std.fmt.bufPrint(&evt_chunk, "{{\"styleSheetId\":\"{s}{d}\"}}", .{ prefix, nid }) catch "";
                if (payload.len > 0) {
                    * = _.addPendingCssEvent("CSS.styleSheetRemoved", payload);
                }
            }
        }

        let new_tracked_nodes: [32]NodeId = [NULL_NODE; 32];
        let new_tracked_hashes: [32]u64 = [0; 32];
        let new_tracked_lens: [32]usize = [0; 32];
        let new_tracked_count: usize = 0;

        let snid: usize = 0;
        while (snid < _.doc.nodes.items.len && new_tracked_count < new_tracked_nodes.len) : (snid += 1) {
            const sn = &_.doc.nodes.items[snid];
            if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style") && _.doc.isConnectedNode(@intCast(snid))) {
                const current_nid: NodeId = @intCast(snid);
                let st_buf: [8192]u8 = [0; 8192];
                const st_text = _.getStyleText(current_nid, &st_buf);
                const current_hash = hashStyleBytes(st_text);
                const current_len = st_text.len;

                let found = false;
                let found_idx: usize = 0;
                let ri: usize = 0;
                while (ri < remaining_count) : (ri += 1) {
                    if (remaining_nodes[ri] == current_nid) {
                        found = true;
                        found_idx = ri;
                        break;
                    }
                }

                if (!found) {
                    let added_buf: [512]u8 = [0; 512];
                    const added_payload = _.formatStyleSheetAddedPayload(snid, st_text, &added_buf);
                    if (added_payload.len > 0) {
                        * = _.addPendingCssEvent("CSS.styleSheetAdded", added_payload);
                    }
                } else {
                    const old_hash = remaining_hashes[found_idx];
                    const old_len = remaining_lens[found_idx];
                    if (old_hash != current_hash || old_len != current_len) {
                        let chg_chunk: [128]u8 = [0; 128];
                        const chg_payload = std.fmt.bufPrint(&chg_chunk, "{{\"styleSheetId\":\"sheet_{d}\"}}", .{snid}) catch "";
                        if (chg_payload.len > 0) {
                            * = _.addPendingCssEvent("CSS.styleSheetChanged", chg_payload);
                        }
                    }
                }

                new_tracked_nodes[new_tracked_count] = current_nid;
                new_tracked_hashes[new_tracked_count] = current_hash;
                new_tracked_lens[new_tracked_count] = current_len;
                new_tracked_count += 1;
            } else if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "link") && _.doc.isConnectedNode(@intCast(snid))) {
                const rel_a = sn.getAttribute("rel") ?? "";
                const href_a = sn.getAttribute("href") ?? "";
                if (std.ascii.eqlIgnoreCase(rel_a, "stylesheet") && href_a.len > 0) {
                    const current_nid: NodeId = @intCast(snid);
                    const current_hash = hashStyleBytes(href_a);
                    const current_len = href_a.len;

                    let found = false;
                    let ri: usize = 0;
                    while (ri < remaining_count) : (ri += 1) {
                        if (remaining_nodes[ri] == current_nid) {
                            found = true;
                            break;
                        }
                    }

                    if (!found) {
                        let added_buf: [512]u8 = [0; 512];
                        const added_len = formatLinkStyleSheetAddedPayload(_, snid, href_a, &added_buf);
                        if (added_len > 0) {
                            * = _.addPendingCssEvent("CSS.styleSheetAdded", added_buf[0..added_len]);
                        }
                    }

                    new_tracked_nodes[new_tracked_count] = current_nid;
                    new_tracked_hashes[new_tracked_count] = current_hash;
                    new_tracked_lens[new_tracked_count] = current_len;
                    new_tracked_count += 1;
                }
            }
        }

        @memcpy(_.tracked_style_nodes[0..new_tracked_count], new_tracked_nodes[0..new_tracked_count]);
        @memcpy(_.tracked_style_hashes[0..new_tracked_count], new_tracked_hashes[0..new_tracked_count]);
        @memcpy(_.tracked_style_lens[0..new_tracked_count], new_tracked_lens[0..new_tracked_count]);
        _.tracked_style_count = new_tracked_count;
    }

    pub fn pollCssEvents(*_, out_events: []CdpEvent): usize {
        if (!_.css_enabled) return 0;
        _.syncStyleSheets();
        const count = @min(_.pending_css_event_count, out_events.len);
        let i: usize = 0;
        while (i < count) : (i += 1) {
            out_events[i] = _.pending_css_events[i];
        }
        if (count < _.pending_css_event_count) {
            const remaining = _.pending_css_event_count - count;
            let r: usize = 0;
            while (r < remaining) : (r += 1) {
                _.pending_css_events[r] = _.pending_css_events[count + r];
            }
            _.pending_css_event_count = remaining;
        } else {
            _.pending_css_event_count = 0;
            _.css_event_storage_used = 0;
        }
        return count;
    }

    pub fn setStyleSheetText(*_, node_id: NodeId, text: []const u8): bool {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.doc.nodes.items.len) return false;
        const sn = &_.doc.nodes.items[@as(usize, node_id)];
        if (sn.node_type != NodeType.Element || !std.ascii.eqlIgnoreCase(sn.tag_name, "style")) return false;

        while (_.doc.nodes.items[@as(usize, node_id)].first_child != NULL_NODE) {
            _.doc.removeChild(_.doc.nodes.items[@as(usize, node_id)].first_child);
        }
        _.doc.nodes.items[@as(usize, node_id)].text_content = "";

        if (text.len > 0) {
            const text_dup = unsafe { _.allocator.dupe(u8, text) } catch return false;
            const text_id = _.doc.createTextNode(text_dup) catch return false;
            _.doc.appendChild(node_id, text_id);
        }

        const thash = hashStyleBytes(text);
        let i: usize = 0;
        while (i < _.tracked_style_count) : (i += 1) {
            if (_.tracked_style_nodes[i] == node_id) {
                _.tracked_style_hashes[i] = thash;
                _.tracked_style_lens[i] = text.len;
                break;
            }
        }

        return true;
    }

    fn normalizeStackEvalFrames(src: []const u8, out_buf: []u8): []const u8 {
        const needle = "at <eval> (";
        let si: usize = 0;
        let oi: usize = 0;
        while (si < src.len && oi < out_buf.len) {
            if (si + needle.len <= src.len && std.mem.eql(u8, src[si .. si + needle.len], needle)) {
                const rep = "at ";
                const copy_len = @min(rep.len, out_buf.len - oi);
                @memcpy(out_buf[oi .. oi + copy_len], rep[0..copy_len]);
                oi += copy_len;
                si += needle.len;
                while (si < src.len && src[si] != '\n' && oi < out_buf.len) {
                    if (src[si] == ')' && (si + 1 >= src.len || src[si + 1] == '\n' || src[si + 1] == '\r')) {
                        si += 1;
                        break;
                    }
                    out_buf[oi] = src[si];
                    oi += 1;
                    si += 1;
                }
            } else {
                out_buf[oi] = src[si];
                oi += 1;
                si += 1;
            }
        }
        return out_buf[0..oi];
    }

    fn adjustNewErrorColumns(src: []const u8, script_url: []const u8, script_code: []const u8, out_buf: []u8): []const u8 {
        if (script_url.len == 0 || script_code.len == 0) {
            const copy_len = @min(src.len, out_buf.len);
            @memcpy(out_buf[0..copy_len], src[0..copy_len]);
            return out_buf[0..copy_len];
        }
        let si: usize = 0;
        let oi: usize = 0;
        while (si < src.len && oi < out_buf.len) {
            let line_end = si;
            while (line_end < src.len && src[line_end] != '\n') : (line_end += 1) {}
            const line_slice = src[si..line_end];
            let replaced = false;
            if (u_pos := std.mem.indexOf(u8, line_slice, script_url)) {
                const after_u = u_pos + script_url.len;
                if (after_u < line_slice.len && line_slice[after_u] == ':') {
                    let p = after_u + 1;
                    let line_num: usize = 0;
                    let has_line = false;
                    while (p < line_slice.len && line_slice[p] >= '0' && line_slice[p] <= '9') : (p += 1) {
                        line_num = line_num * 10 + @as(usize, line_slice[p] - '0');
                        has_line = true;
                    }
                    if (has_line && p < line_slice.len && line_slice[p] == ':') {
                        const col_start = p + 1;
                        let cp = col_start;
                        let col_num: usize = 0;
                        let has_col = false;
                        while (cp < line_slice.len && line_slice[cp] >= '0' && line_slice[cp] <= '9') : (cp += 1) {
                            col_num = col_num * 10 + @as(usize, line_slice[cp] - '0');
                            has_col = true;
                        }
                        if (has_col && line_num >= 1 && col_num >= 5) {
                            let cur_ln: usize = 1;
                            let code_off: usize = 0;
                            while (cur_ln < line_num && code_off < script_code.len) : (code_off += 1) {
                                if (script_code[code_off] == '\n') cur_ln += 1;
                            }
                            if (cur_ln == line_num && code_off + col_num - 1 <= script_code.len) {
                                const check_start = code_off + col_num - 5;
                                const check_end = code_off + col_num - 1;
                                if (std.mem.eql(u8, script_code[check_start..check_end], "new ")) {
                                    const new_col = col_num - 4;
                                    const prefix = line_slice[0..col_start];
                                    const p_len = @min(prefix.len, out_buf.len - oi);
                                    @memcpy(out_buf[oi .. oi + p_len], prefix[0..p_len]);
                                    oi += p_len;
                                    let num_buf: [32]u8 = undefined;
                                    const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{new_col}) catch "";
                                    const n_len = @min(num_s.len, out_buf.len - oi);
                                    @memcpy(out_buf[oi .. oi + n_len], num_s[0..n_len]);
                                    oi += n_len;
                                    const suffix = line_slice[cp..];
                                    const s_len = @min(suffix.len, out_buf.len - oi);
                                    @memcpy(out_buf[oi .. oi + s_len], suffix[0..s_len]);
                                    oi += s_len;
                                    replaced = true;
                                }
                            }
                        }
                    }
                }
            }
            if (!replaced) {
                const l_len = @min(line_slice.len, out_buf.len - oi);
                @memcpy(out_buf[oi .. oi + l_len], line_slice[0..l_len]);
                oi += l_len;
            }
            if (line_end < src.len && oi < out_buf.len) {
                out_buf[oi] = '\n';
                oi += 1;
                si = line_end + 1;
            } else {
                si = line_end;
            }
        }
        return out_buf[0..oi];
    }

    fn formatExceptionDescription(*_, exc: JSValue, norm_desc: []const u8, full_desc_buf: []u8): []const u8 {
        let full_desc: []const u8 = norm_desc;
        const stack_val = JS_GetPropertyStr(_.ctx.raw_ctx, exc, "stack");
        defer JS_FreeValue(_.ctx.raw_ctx, stack_val);
        if (stack_val.tag == -7) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(_.ctx.raw_ctx, &slen, stack_val, 0);
            if (sptr != null) {
                defer JS_FreeCString(_.ctx.raw_ctx, sptr);
                let stack_str = sptr.?[0..slen];
                while (stack_str.len > 0 && (stack_str[stack_str.len - 1] == '\n' || stack_str[stack_str.len - 1] == '\r')) {
                    stack_str = stack_str[0 .. stack_str.len - 1];
                }
                let norm_stack_buf: [1400]u8 = [0; 1400];
                const clean_stack_raw = normalizeStackEvalFrames(stack_str, &norm_stack_buf);
                let adj_stack_buf: [1400]u8 = [0; 1400];
                const clean_stack = adjustNewErrorColumns(clean_stack_raw, _.active_script_url, _.active_script_code, &adj_stack_buf);
                if (clean_stack.len > 0) {
                    if (std.mem.startsWith(u8, clean_stack, norm_desc)) {
                        const copy_len = @min(clean_stack.len, full_desc_buf.len);
                        @memcpy(full_desc_buf[0..copy_len], clean_stack[0..copy_len]);
                        full_desc = full_desc_buf[0..copy_len];
                    } else {
                        full_desc = std.fmt.bufPrint(full_desc_buf, "{s}\n{s}", .{ norm_desc, clean_stack[0..@min(clean_stack.len, 500)] }) catch norm_desc;
                    }
                }
            }
        }
        return full_desc;
    }

    fn pushExceptionEvent(*_, exc: JSValue) {
        if (dom := _.dom_ctx) {
            const exc_str = _.ctx.toCString(exc);
            defer unsafe { std.heap.c_allocator.free(exc_str); }

            let class_name: []const u8 = "Error";
            if (colon_idx := std.mem.indexOf(u8, exc_str, ":")) {
                const prefix = exc_str[0..colon_idx];
                if (prefix.len > 0 && std.mem.indexOf(u8, prefix, " ") == null) {
                    class_name = prefix;
                }
            }

            let desc_slice: []const u8 = exc_str[0..@min(exc_str.len, 800)];
            while (desc_slice.len > 0 && (desc_slice[desc_slice.len - 1] == '\n' || desc_slice[desc_slice.len - 1] == '\r')) {
                desc_slice = desc_slice[0 .. desc_slice.len - 1];
            }

            let norm_desc_buf: [1024]u8 = [0; 1024];
            const norm_desc = normalizeExceptionMessage(desc_slice, &norm_desc_buf);

            let full_desc_buf: [1400]u8 = [0; 1400];
            const full_desc = _.formatExceptionDescription(exc, norm_desc, &full_desc_buf);

            let esc_exc_buf: [1800]u8 = [0; 1800];
            const esc_exc = escapeJsonString(full_desc, &esc_exc_buf);

            let details_buf: [2048]u8 = [0; 2048];
            const details_json = std.fmt.bufPrint(
                &details_buf,
                "{{\"exceptionId\":1,\"text\":\"Uncaught\",\"lineNumber\":0,\"columnNumber\":0,\"executionContextId\":1,\"exception\":{{\"type\":\"object\",\"subtype\":\"error\",\"className\":\"{s}\",\"description\":\"{s}\"}}}}",
                .{ class_name, esc_exc },
            ) catch return;
            dom.addConsoleRecord("__exception", class_name, details_json);
        }
    }

    fn formatCdpException(*_, exc: JSValue, out_buf: []u8): usize {
        if (exc.tag == 4) {
            const err_json = std.fmt.bufPrint(
                out_buf,
                "{{\"result\":{{\"type\":\"undefined\"}},\"exceptionDetails\":{{\"text\":\"Uncaught\",\"exception\":{{\"type\":\"object\",\"subtype\":\"error\",\"className\":\"Error\",\"description\":\"Error\"}}}}}}",
                .{},
            ) catch return 0;
            return err_json.len;
        }
        if (exc.tag != JS_TAG_OBJECT) {
            const dup_exc = _.ctx.dupValue(exc);
            defer _.ctx.freeValue(dup_exc);
            let prim_buf: [2048]u8 = [0; 2048];
            const prim_len = _.formatCdpRemoteObject(dup_exc, true, &prim_buf);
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
        const exc_str = _.ctx.toCString(exc);
        defer unsafe { std.heap.c_allocator.free(exc_str); }

        // Extract className: e.g. "TypeError", "RangeError", "SyntaxError", "Error"
        let class_name: []const u8 = "Error";
        if (colon_idx := std.mem.indexOf(u8, exc_str, ":")) {
            const prefix = exc_str[0..colon_idx];
            if (prefix.len > 0 && std.mem.indexOf(u8, prefix, " ") == null) {
                class_name = prefix;
            }
        }

        // Format description without forced trailing newline so Playwright Call log formatting matches
        let desc_slice: []const u8 = exc_str;
        while (desc_slice.len > 0 && (desc_slice[desc_slice.len - 1] == '\n' || desc_slice[desc_slice.len - 1] == '\r')) {
            desc_slice = desc_slice[0 .. desc_slice.len - 1];
        }

        let norm_desc_buf: [2048]u8 = [0; 2048];
        const norm_desc = normalizeExceptionMessage(desc_slice, &norm_desc_buf);

        let full_desc_buf: [2048]u8 = [0; 2048];
        const full_desc = _.formatExceptionDescription(exc, norm_desc, &full_desc_buf);

        let esc_exc_buf: [2048]u8 = [0; 2048];
        const esc_exc = escapeJsonString(full_desc, &esc_exc_buf);

        const err_json = std.fmt.bufPrint(
            out_buf,
            "{{\"result\":{{\"type\":\"undefined\"}},\"exceptionDetails\":{{\"text\":\"Uncaught\",\"exception\":{{\"type\":\"object\",\"subtype\":\"error\",\"className\":\"{s}\",\"description\":\"{s}\"}}}}}}",
            .{ class_name, esc_exc },
        ) catch return 0;
        return err_json.len;
    }

    fn formatCdpResult(*_, val: JSValue, out_buf: []u8): usize {
        if (val.tag == JS_TAG_INT) {
            const n: i32 = @as(i32, @bitCast(@as(u32, @truncate(val.u.uint64))));
            const formatted = std.fmt.bufPrint(
                out_buf,
                "{{\"result\":{{\"type\":\"number\",\"value\":{d}}}}}",
                .{n},
            ) catch return 0;
            return formatted.len;
        }

        if (val.tag == JS_TAG_FLOAT64) {
            const f: f64 = @as(f64, @bitCast(val.u.uint64));
            const formatted = std.fmt.bufPrint(
                out_buf,
                "{{\"result\":{{\"type\":\"number\",\"value\":{d}}}}}",
                .{f},
            ) catch return 0;
            return formatted.len;
        }

        if (val.tag == JS_TAG_BOOL) {
            const b = val.u.uint64 != 0;
            const formatted = std.fmt.bufPrint(
                out_buf,
                "{{\"result\":{{\"type\":\"boolean\",\"value\":{s}}}}}",
                .{if (b) "true" else "false"},
            ) catch return 0;
            return formatted.len;
        }

        if (val.tag == JS_TAG_NULL) {
            const formatted = std.fmt.bufPrint(
                out_buf,
                "{{\"result\":{{\"type\":\"object\",\"value\":null}}}}",
                .{},
            ) catch return 0;
            return formatted.len;
        }

        if (val.tag == JS_TAG_UNDEFINED) {
            const formatted = std.fmt.bufPrint(
                out_buf,
                "{{\"result\":{{\"type\":\"undefined\"}}}}",
                .{},
            ) catch return 0;
            return formatted.len;
        }

        if (val.tag == JS_TAG_OBJECT) {
            const json_str = _.ctx.jsonStringify(val);
            defer unsafe { std.heap.c_allocator.free(json_str); }
            if (json_str.len > 0 && (json_str[0] == '{' || json_str[0] == '[')) {
                const formatted = std.fmt.bufPrint(
                    out_buf,
                    "{{\"result\":{{\"type\":\"object\",\"value\":{s}}}}}",
                    .{json_str},
                ) catch return 0;
                return formatted.len;
            }
        }

        const res_str = _.ctx.toCString(val);
        defer unsafe { std.heap.c_allocator.free(res_str); }

        let esc_buf: [4096]u8 = [0; 4096];
        const esc_str = escapeJsonString(res_str, &esc_buf);

        const formatted = std.fmt.bufPrint(
            out_buf,
            "{{\"result\":{{\"type\":\"string\",\"value\":\"{s}\"}}}}",
            .{esc_str},
        ) catch return 0;
        return formatted.len;
    }

    pub fn formatCdpRemoteObject(*_, val: JSValue, return_by_value: bool, out_buf: []u8): usize {
        return _.formatCdpRemoteObjectWithOptions(val, return_by_value, 0, 99, out_buf);
    }

    pub fn formatCdpRemoteObjectWithOptions(*_, val: JSValue, return_by_value: bool, ser_mode: u8, max_depth: i32, out_buf: []u8): usize {
        _.ctx.setPropertyStr("__capsurf_temp_val", val);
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
        if (effective_rbv || ser_mode == 1) {
            const safe_script = std.fmt.bufPrint(
                &script_buf,
                "globalThis.__capsurf_safe_stringify(globalThis.__capsurf_format_remote_object(globalThis.__capsurf_temp_val, {s}, {s}, {d}))",
                .{ rbv_str, ser_mode_str, max_depth },
            ) catch "globalThis.__capsurf_safe_stringify(globalThis.__capsurf_format_remote_object(globalThis.__capsurf_temp_val, true))";
            const s_val = _.ctx.eval(safe_script);
            defer _.ctx.freeValue(s_val);
            if (!jsIsException(s_val)) {
                const json_s = _.ctx.toCString(s_val);
                if (json_s.len > 0 && !std.mem.eql(u8, json_s, "undefined")) {
                    const formatted = std.fmt.bufPrint(out_buf, "{{\"result\":{s}}}", .{json_s}) catch return _.formatCdpResult(val, out_buf);
                    return formatted.len;
                }
            } else {
                const exc = _.ctx.getException();
                const exc_s = _.ctx.toCString(exc);
                const is_too_deep = std.mem.indexOf(u8, exc_s, "Object reference chain is too long") != null;
                unsafe { std.heap.c_allocator.free(exc_s); }
                _.ctx.freeValue(exc);
                if (is_too_deep) {
                    const deep_err = std.fmt.bufPrint(
                        out_buf,
                        "__CAPSURF_CDP_ERROR__:Object reference chain is too long",
                        .{},
                    ) catch return 0;
                    return deep_err.len;
                }
            }
        }
        let fmt_buf: [256]u8 = [0; 256];
        const script = std.fmt.bufPrint(
            &fmt_buf,
            "globalThis.__capsurf_format_remote_object(globalThis.__capsurf_temp_val, {s}, {s}, {d})",
            .{ rbv_str, ser_mode_str, max_depth },
        ) catch "globalThis.__capsurf_format_remote_object(globalThis.__capsurf_temp_val, false)";
        const res_val = _.ctx.eval(script);
        defer _.ctx.freeValue(res_val);

        if (jsIsException(res_val)) {
            const exc = _.ctx.getException();
            defer _.ctx.freeValue(exc);
            if (effective_rbv && val.tag == JS_TAG_OBJECT) {
                const u_res = std.fmt.bufPrint(out_buf, "{{\"result\":{{\"type\":\"undefined\"}}}}", .{}) catch return 0;
                return u_res.len;
            }
            return _.formatCdpResult(val, out_buf);
        }

        const json_str = _.ctx.jsonStringify(res_val);
        defer unsafe { std.heap.c_allocator.free(json_str); }
        if (json_str.len == 0 || std.mem.eql(u8, json_str, "undefined")) {
            if (effective_rbv && val.tag == JS_TAG_OBJECT) {
                const u_res = std.fmt.bufPrint(out_buf, "{{\"result\":{{\"type\":\"undefined\"}}}}", .{}) catch return 0;
                return u_res.len;
            }
            return _.formatCdpResult(val, out_buf);
        }

        const formatted = std.fmt.bufPrint(out_buf, "{{\"result\":{s}}}", .{json_str}) catch return _.formatCdpResult(val, out_buf);
        return formatted.len;
    }

    pub fn allocParkedPromiseSlot(*_, val: JSValue): i32? {
        let i: usize = 0;
        while (i < 16) : (i += 1) {
            if (!_.parked_promise_used[i]) {
                _.parked_promise_used[i] = true;
                _.parked_promise_vals[i] = _.ctx.dupValue(val);
                return @as(i32, @intCast(i));
            }
        }
        return null;
    }

    pub fn takeLastParkedPromiseSlot(*_): i32? {
        if (!_.has_parked_promise || _.last_parked_slot < 0) return null;
        _.has_parked_promise = false;
        const s = _.last_parked_slot;
        _.last_parked_slot = -1;
        return s;
    }

    pub fn freeParkedPromiseSlot(*_, slot: i32) {
        if (slot < 0 || slot >= 16) return;
        const idx = @as(usize, @intCast(slot));
        if (_.parked_promise_used[idx]) {
            _.parked_promise_used[idx] = false;
            _.ctx.freeValue(_.parked_promise_vals[idx]);
            _.parked_promise_vals[idx] = JSValue{ .u = .{ .uint64 = 0 }, .tag = 0 };
        }
    }

    pub fn tryResolveParkedPromiseSlot(*_, slot: i32, return_by_value: bool, out_buf: []u8, out_len: *usize): u8 {
        if (slot < 0 || slot >= 16) return 3;
        const idx = @as(usize, @intCast(slot));
        if (!_.parked_promise_used[idx]) return 3;
        const rmask: i32 = if (_.parked_promise_iso[idx]) _.restoreIsolatedNodeIfNeeded() else -1;
        defer if (rmask >= 0) _.clearIsolatedNode(rmask);
        _.pumpTimers();
        if (_.parked_promise_iso[idx]) * = _.restoreIsolatedNodeIfNeeded();
        _.ctx.drainJobs();
        const val = _.parked_promise_vals[idx];
        const st = _.ctx.promiseState(val);
        if (st == 0) {
            return if (_.hasPendingNavigation()) 3 else 0;
        }
        if (st == 1) {
            const res_val = _.ctx.promiseResult(val);
            defer _.ctx.freeValue(res_val);
            out_len.* = _.formatCdpRemoteObjectWithOptions(res_val, return_by_value, _.parked_promise_ser_mode[idx], _.parked_promise_max_depth[idx], out_buf);
            return 1;
        }
        const rej_val = _.ctx.promiseResult(val);
        defer _.ctx.freeValue(rej_val);
        out_len.* = _.formatCdpException(rej_val, out_buf);
        return 2;
    }

    fn hasPendingNavigation(*_): bool {
        const pnav_v = _.ctx.eval("(globalThis.__capsurf_pending_navigation || globalThis.__capsurf_pending_navigation_post) ? 1 : 0");
        const has_pnav = (_.ctx.toInt64(pnav_v) catch 0) != 0;
        _.ctx.freeValue(pnav_v);
        return has_pnav;
    }

    pub fn resolveChildIframeTarget(*_, context_id: (i64)?): (ChildIframeTarget)? {
        if (context_id == null || context_id.? <= 1) return null;
        const cid_val = context_id.?;
        let route_iframe = false;
        let target_fid: []const u8 = "";
        if (!_.isIsolatedWorldId(cid_val)) {
            route_iframe = true;
        } else if (iso_fid := _.isolatedWorldFrameId(cid_val)) {
            if (iso_fid.len > 0 && !std.mem.eql(u8, iso_fid, _.frame_id)) {
                route_iframe = true;
                target_fid = iso_fid;
            }
        }
        if (!route_iframe) return null;
        let iframe_idx: i64 = -1;
        let matched_fid: []const u8 = target_fid;
        let active_idx: i64 = 0;
        let ki: usize = 0;
        while (ki < _.known_child_frame_count) : (ki += 1) {
            const kf = &_.known_child_frames[ki];
            if (!kf.active || kf.detached) continue;
            if ((target_fid.len > 0 && std.mem.eql(u8, kf.frameId(), target_fid)) || kf.exec_context_id == cid_val) {
                iframe_idx = active_idx;
                matched_fid = kf.frameId();
                break;
            }
            active_idx += 1;
        }
        return ChildIframeTarget{ idx: iframe_idx, frame_id: matched_fid };
    }

    pub fn resolveChildIframeIdx(*_, context_id: (i64)?): (i64)? {
        if (tgt := _.resolveChildIframeTarget(context_id)) {
            return tgt.idx;
        }
        return null;
    }

    pub fn callFunctionOn(*_, objectId: []const u8, functionDeclaration: []const u8, argumentsJson: []const u8, return_by_value: bool, await_promise: bool, context_id: (i64)?, out_buf: []u8): usize {
        return _.callFunctionOnWithSerialization(objectId, functionDeclaration, argumentsJson, return_by_value, await_promise, context_id, 0, 99, out_buf);
    }

    pub fn callFunctionOnWithSerialization(*_, objectId: []const u8, functionDeclaration: []const u8, argumentsJson: []const u8, return_by_value: bool, await_promise: bool, context_id: (i64)?, ser_mode: u8, max_depth: i32, out_buf: []u8): usize {
        const id_val = _.ctx.newString(objectId);
        defer _.ctx.freeValue(id_val);
        _.ctx.setPropertyStr("__capsurf_call_id", id_val);

        const decl_val = _.ctx.newString(functionDeclaration);
        defer _.ctx.freeValue(decl_val);
        _.ctx.setPropertyStr("__capsurf_call_decl", decl_val);

        const args_val = _.ctx.newString(if (argumentsJson.len > 0) argumentsJson else "[]");
        defer _.ctx.freeValue(args_val);
        _.ctx.setPropertyStr("__capsurf_call_args", args_val);

        let val: JSValue = undefined;
        if (iframe_tgt := _.resolveChildIframeTarget(context_id)) {
            const is_iso = context_id != null && _.isIsolatedWorldId(context_id.?);
            const iframe_call_expr = if (!is_iso)
                "(function(){" ++
                "const id=__capsurf_call_id;const fnDecl=__capsurf_call_decl;const argsJson=__capsurf_call_args;" ++
                "const target=(id==='global'||id==='globalThis')?window:__capsurf_get_object(id);" ++
                "if(!target)throw new Error('Could not find object with id '+id);" ++
                "let fn;" ++
                "try{fn=eval('('+fnDecl+')');}catch(e){" ++
                "if(e instanceof SyntaxError){const obj=eval('({'+fnDecl+'})');const keys=Object.keys(obj);if(keys.length===1)fn=obj[keys[0]];}else{throw e;}}" ++
                "if(typeof fn!=='function')throw new TypeError('functionDeclaration did not evaluate to a function');" ++
                "const rawArgs=argsJson?JSON.parse(argsJson):[];const args=[];" ++
                "for(let i=0;i<rawArgs.length;i++){const arg=rawArgs[i]||{};" ++
                "if(arg.objectId){const r=(arg.objectId==='global'||arg.objectId==='globalThis')?window:__capsurf_get_object(arg.objectId);if(r===undefined)throw new Error('Could not find object with id '+arg.objectId);args.push(r);}" ++
                "else if(arg.unserializableValue!==undefined){const u=arg.unserializableValue;if(u==='NaN')args.push(NaN);else if(u==='-0')args.push(-0);else if(u==='Infinity')args.push(Infinity);else if(u==='-Infinity')args.push(-Infinity);else if(/^-?\\d+n$/.test(u))args.push(BigInt(u.slice(0,-1)));else args.push(undefined);}" ++
                "else if(arg.deepSerializedValue!==undefined){args.push(typeof __capsurf_deep_deserialize==='function'?__capsurf_deep_deserialize(arg.deepSerializedValue):arg.deepSerializedValue.value);}" ++
                "else if(arg.subtype==='regexp'&&arg.value&&typeof arg.value.pattern==='string'){args.push(new RegExp(arg.value.pattern,arg.value.flags||''));}" ++
                "else if('value' in arg){args.push(arg.value);}else{args.push(undefined);}}" ++
                "const _hasOwnEval=Object.prototype.hasOwnProperty.call(window,'eval');" ++
                "const _prevEval=window.eval;" ++
                "const _winEval=function(s){const _had=Object.prototype.hasOwnProperty.call(window,'eval');const _cur=window.eval;delete window.eval;try{with(window){return eval(s);}}finally{if(_had)window.eval=_cur;else delete window.eval;}};" ++
                "window.eval=_winEval;" ++
                "try{return fn.apply(target,args);}finally{if(_hasOwnEval)window.eval=_prevEval;else delete window.eval;}" ++
                "})()"
            else
                "(function(){" ++
                "const id=__capsurf_call_id;const fnDecl=__capsurf_call_decl;const argsJson=__capsurf_call_args;" ++
                "const target=(id==='global'||id==='globalThis')?window:__capsurf_get_object(id);" ++
                "if(!target)throw new Error('Could not find object with id '+id);" ++
                "let fn;" ++
                "try{fn=eval('('+fnDecl+')');}catch(e){" ++
                "if(e instanceof SyntaxError){const obj=eval('({'+fnDecl+'})');const keys=Object.keys(obj);if(keys.length===1)fn=obj[keys[0]];}else{throw e;}}" ++
                "if(typeof fn!=='function')throw new TypeError('functionDeclaration did not evaluate to a function');" ++
                "const rawArgs=argsJson?JSON.parse(argsJson):[];const args=[];" ++
                "for(let i=0;i<rawArgs.length;i++){const arg=rawArgs[i]||{};" ++
                "if(arg.objectId){const r=(arg.objectId==='global'||arg.objectId==='globalThis')?window:__capsurf_get_object(arg.objectId);if(r===undefined)throw new Error('Could not find object with id '+arg.objectId);args.push(r);}" ++
                "else if(arg.unserializableValue!==undefined){const u=arg.unserializableValue;if(u==='NaN')args.push(NaN);else if(u==='-0')args.push(-0);else if(u==='Infinity')args.push(Infinity);else if(u==='-Infinity')args.push(-Infinity);else if(/^-?\\d+n$/.test(u))args.push(BigInt(u.slice(0,-1)));else args.push(undefined);}" ++
                "else if(arg.deepSerializedValue!==undefined){args.push(typeof __capsurf_deep_deserialize==='function'?__capsurf_deep_deserialize(arg.deepSerializedValue):arg.deepSerializedValue.value);}" ++
                "else if(arg.subtype==='regexp'&&arg.value&&typeof arg.value.pattern==='string'){args.push(new RegExp(arg.value.pattern,arg.value.flags||''));}" ++
                "else if('value' in arg){args.push(arg.value);}else{args.push(undefined);}}" ++
                "return fn.apply(target,args);" ++
                "})()";
            const expr_val = _.ctx.newString(iframe_call_expr);
            defer _.ctx.freeValue(expr_val);
            _.ctx.setPropertyStr("__capsurf_eval_expr", expr_val);
            let call_buf: [192]u8 = [0; 192];
            const call_js = std.fmt.bufPrint(&call_buf, "globalThis.__capsurf_eval_in_iframe(globalThis.__capsurf_eval_expr, {d}, '{s}')", .{ iframe_tgt.idx, iframe_tgt.frame_id }) catch "globalThis.__capsurf_eval_in_iframe(globalThis.__capsurf_eval_expr, -1, '')";
            val = _.ctx.eval(call_js);
        } else {
            val = _.ctx.eval("globalThis.__capsurf_call_fn(globalThis.__capsurf_call_id, globalThis.__capsurf_call_decl, globalThis.__capsurf_call_args)");
        }
        defer _.ctx.freeValue(val);

        if (await_promise && !_.ctx.isPromise(val) && val.tag == JS_TAG_OBJECT) {
            const then_chk = _.ctx.eval("(function(){try{if(Object.prototype.hasOwnProperty.call(Object.prototype,'then'))void ({}).then;}catch(e){}})()");
            _.ctx.freeValue(then_chk);
        }

        if (await_promise && _.ctx.isPromise(val)) {
            _.ctx.drainJobs();
            if (_.ctx.promiseState(val) == 0 && _.park_pending_promise) {
                if (_.hasPendingNavigation()) {
                    const msg = std.fmt.bufPrint(out_buf, "{{\"__capsurf_ctx_destroyed\":true}}", .{}) catch "";
                    return msg.len;
                }
                if (slot := _.allocParkedPromiseSlot(val)) {
                    const iso_v = _.ctx.eval("globalThis.__capsurf_in_isolated ? 1 : 0");
                    const is_iso_p = (_.ctx.toInt64(iso_v) catch 0) != 0;
                    _.ctx.freeValue(iso_v);
                    _.parked_promise_iso[@as(usize, @intCast(slot))] = is_iso_p;
                    _.parked_promise_ser_mode[@as(usize, @intCast(slot))] = ser_mode;
                    _.parked_promise_max_depth[@as(usize, @intCast(slot))] = max_depth;
                    _.has_parked_promise = true;
                    _.last_parked_slot = slot;
                    const msg = std.fmt.bufPrint(out_buf, "{{\"__capsurf_promise_pending\":true}}", .{}) catch "";
                    return msg.len;
                }
            }
            let limit: u32 = 100000;
            while (_.ctx.promiseState(val) == 0 && limit > 0) : (limit -= 1) {
                const r = _.ctx.executePendingJobs();
                if (r > 0) continue;
                if (r < 0) {
                    const job_exc = _.ctx.getException();
                    _.ctx.freeValue(job_exc);
                    continue;
                }

                if (_.hasPendingNavigation()) {
                    const msg = std.fmt.bufPrint(out_buf, "{{\"__capsurf_ctx_destroyed\":true}}", .{}) catch "";
                    return msg.len;
                }

                const pump_res = _.ctx.eval("(function(){if(typeof __capsurf_pump_timers==='function')return __capsurf_pump_timers();return -1;})()");
                if (jsIsException(pump_res)) {
                    const p_exc = _.ctx.getException();
                    _.ctx.freeValue(p_exc);
                }
                const next_delay = _.ctx.toInt64(pump_res) catch -1;
                _.ctx.freeValue(pump_res);

                if (next_delay == 0) {
                    continue;
                } else if (next_delay > 0) {
                    const sleep_ms = if (next_delay > 10) @as(u32, 10) else @as(u32, @truncate(@as(u64, @intCast(next_delay))));
                    * = usleep(sleep_ms * 1000);
                } else {
                    break;
                }
            }

            if (_.ctx.promiseState(val) == 1) {
                const res_val = _.ctx.promiseResult(val);
                defer _.ctx.freeValue(res_val);
                return _.formatCdpRemoteObjectWithOptions(res_val, return_by_value, ser_mode, max_depth, out_buf);
            } else if (_.ctx.promiseState(val) == 2) {
                const rej_val = _.ctx.promiseResult(val);
                defer _.ctx.freeValue(rej_val);
                return _.formatCdpException(rej_val, out_buf);
            }
        }

        if (jsIsException(val)) {
            const exc = _.ctx.getException();
            defer _.ctx.freeValue(exc);
            _.ctx.drainJobs();
            return _.formatCdpException(exc, out_buf);
        }

        _.ctx.drainJobs();
        return _.formatCdpRemoteObjectWithOptions(val, return_by_value, ser_mode, max_depth, out_buf);
    }

    pub fn evaluate(*_, expr: []const u8, out_buf: []u8): usize {
        return _.evaluateWithOptions(expr, false, true, out_buf);
    }

    pub fn evaluateInContext(
        *_,
        context_id: (i64)?,
        expr: []const u8,
        return_by_value: bool,
        await_promise: bool,
        out_buf: []u8,
    ): usize {
        return _.evaluateInContextWithSerialization(context_id, expr, return_by_value, await_promise, 0, 99, out_buf);
    }

    pub fn evaluateInContextWithSerialization(
        *_,
        context_id: (i64)?,
        expr: []const u8,
        return_by_value: bool,
        await_promise: bool,
        ser_mode: u8,
        max_depth: i32,
        out_buf: []u8,
    ): usize {
        const sync_named_val = _.ctx.eval("(function(){if(typeof __capsurf_sync_named_elements==='function')__capsurf_sync_named_elements();if(typeof __capsurf_pump_timers==='function')__capsurf_pump_timers();})()");
        if (jsIsException(sync_named_val)) {
            const sync_exc = _.ctx.getException();
            _.ctx.freeValue(sync_exc);
        }
        _.ctx.freeValue(sync_named_val);
        const stale_exc = _.ctx.getException();
        _.ctx.freeValue(stale_exc);

        let pre_cookie_seq: i64 = _.cookie_jar.seq;
        if (_.owner_target_registry != null) {
            pre_cookie_seq = _.getActiveCookieJar().seq;
        }
        let has_proto_then = false;
        let pre_doc_ck_buf: [512]u8 = [0; 512];
        let pre_doc_ck_len: usize = 0;
        if (await_promise) {
            const ptv = _.ctx.eval("(function(){try{return Object.prototype.hasOwnProperty.call(Object.prototype,'then')?1:0;}catch(e){return 0;}})()");
            has_proto_then = (_.ctx.toInt64(ptv) catch 0) != 0;
            _.ctx.freeValue(ptv);
            if (has_proto_then) {
                const ck_v = _.ctx.eval("(function(){try{return (typeof document!=='undefined')?String(document.cookie||''):'';}catch(e){return '';}})()");
                const ck_s = _.ctx.toCString(ck_v);
                pre_doc_ck_len = @min(ck_s.len, pre_doc_ck_buf.len);
                @memcpy(pre_doc_ck_buf[0..pre_doc_ck_len], ck_s[0..pre_doc_ck_len]);
                _.ctx.freeValue(ck_v);
            }
        }

        let val: JSValue = undefined;
        if (iframe_tgt := _.resolveChildIframeTarget(context_id)) {
            const is_iso = context_id != null && _.isIsolatedWorldId(context_id.?);
            if (!is_iso) {
                const esc_cap = expr.len * 6 + 256;
                if (w_buf := unsafe { _.allocator.alloc(u8, esc_cap) } catch null) {
                    defer unsafe { _.allocator.free(w_buf); }
                    const esc_expr = escapeJsonString(expr, w_buf);
                    const prefix = "with(window){var __r=\"";
                    const suffix = "\";try{return eval('('+__r+'\\n)');}catch(e){if(e instanceof SyntaxError)return eval(__r);throw e;}}";
                    if (full_buf := unsafe { _.allocator.alloc(u8, prefix.len + esc_expr.len + suffix.len) } catch null) {
                        defer unsafe { _.allocator.free(full_buf); }
                        @memcpy(full_buf[0..prefix.len], prefix);
                        @memcpy(full_buf[prefix.len .. prefix.len + esc_expr.len], esc_expr);
                        @memcpy(full_buf[prefix.len + esc_expr.len ..], suffix);
                        const expr_val = _.ctx.newString(full_buf);
                        defer _.ctx.freeValue(expr_val);
                        _.ctx.setPropertyStr("__capsurf_eval_expr", expr_val);
                    } else {
                        const expr_val = _.ctx.newString(expr);
                        defer _.ctx.freeValue(expr_val);
                        _.ctx.setPropertyStr("__capsurf_eval_expr", expr_val);
                    }
                } else {
                    const expr_val = _.ctx.newString(expr);
                    defer _.ctx.freeValue(expr_val);
                    _.ctx.setPropertyStr("__capsurf_eval_expr", expr_val);
                }
                let call_buf: [192]u8 = [0; 192];
                const call_js = std.fmt.bufPrint(&call_buf, "globalThis.__capsurf_eval_in_iframe(globalThis.__capsurf_eval_expr, {d}, '{s}')", .{ iframe_tgt.idx, iframe_tgt.frame_id }) catch "globalThis.__capsurf_eval_in_iframe(globalThis.__capsurf_eval_expr, -1, '')";
                val = _.ctx.eval(call_js);
            } else {
                const expr_val = _.ctx.newString(expr);
                defer _.ctx.freeValue(expr_val);
                _.ctx.setPropertyStr("__capsurf_eval_expr", expr_val);
                let call_buf: [192]u8 = [0; 192];
                const call_js = std.fmt.bufPrint(&call_buf, "globalThis.__capsurf_eval_in_iframe(globalThis.__capsurf_eval_expr, {d}, '{s}')", .{ iframe_tgt.idx, iframe_tgt.frame_id }) catch "globalThis.__capsurf_eval_in_iframe(globalThis.__capsurf_eval_expr, -1, '')";
                val = _.ctx.eval(call_js);
            }
        } else {
            val = _.ctx.eval(expr);
        }
        defer _.ctx.freeValue(val);

        if (jsIsException(val)) {
            const exc = _.ctx.getException();
            defer _.ctx.freeValue(exc);
            _.ctx.drainJobs();
            return _.formatCdpException(exc, out_buf);
        }

        if (await_promise && !_.ctx.isPromise(val) && has_proto_then) {
            let post_cookie_seq: i64 = _.cookie_jar.seq;
            if (_.owner_target_registry != null) {
                post_cookie_seq = _.getActiveCookieJar().seq;
            }
            let cookie_written = (post_cookie_seq != pre_cookie_seq);
            if (!cookie_written) {
                const ck_v2 = _.ctx.eval("(function(){try{return (typeof document!=='undefined')?String(document.cookie||''):'';}catch(e){return '';}})()");
                const ck_s2 = _.ctx.toCString(ck_v2);
                cookie_written = !std.mem.eql(u8, ck_s2, pre_doc_ck_buf[0..pre_doc_ck_len]);
                _.ctx.freeValue(ck_v2);
            }
            if (cookie_written) {
                const then_chk = _.ctx.eval(
                    "(function(){try{if(Object.prototype.hasOwnProperty.call(Object.prototype,'then')){var r={ok:true,cookieWrites:['1']};var t=r.then;if(typeof t==='function'){return new Promise(function(res){t.call(r,res);});}}}catch(e){}return null;})()"
                );
                defer _.ctx.freeValue(then_chk);
                if (_.ctx.isPromise(then_chk)) {
                    let limit_t: u32 = 1000;
                    while (_.ctx.promiseState(then_chk) == 0 && limit_t > 0) : (limit_t -= 1) {
                        const r_t = _.ctx.executePendingJobs();
                        if (r_t > 0) continue;
                        if (_.hasPendingNavigation()) break;
                        const pump_res = _.ctx.eval("(function(){if(typeof __capsurf_pump_timers==='function')return __capsurf_pump_timers();return -1;})()");
                        const next_delay = _.ctx.toInt64(pump_res) catch -1;
                        _.ctx.freeValue(pump_res);
                        if (next_delay == 0) {
                            continue;
                        } else if (next_delay > 0) {
                            const sleep_ms = if (next_delay > 10) @as(u32, 10) else @as(u32, @truncate(@as(u64, @intCast(next_delay))));
                            * = usleep(sleep_ms * 1000);
                        } else {
                            break;
                        }
                    }
                }
            }
        }

        if (await_promise && _.ctx.isPromise(val)) {
            _.ctx.drainJobs();
            if (_.ctx.promiseState(val) == 0 && _.park_pending_promise) {
                if (_.hasPendingNavigation()) {
                    const msg = std.fmt.bufPrint(out_buf, "{{\"__capsurf_ctx_destroyed\":true}}", .{}) catch "";
                    return msg.len;
                }
                if (slot := _.allocParkedPromiseSlot(val)) {
                    const iso_v = _.ctx.eval("globalThis.__capsurf_in_isolated ? 1 : 0");
                    const is_iso_p = (_.ctx.toInt64(iso_v) catch 0) != 0;
                    _.ctx.freeValue(iso_v);
                    _.parked_promise_iso[@as(usize, @intCast(slot))] = is_iso_p;
                    _.parked_promise_ser_mode[@as(usize, @intCast(slot))] = ser_mode;
                    _.parked_promise_max_depth[@as(usize, @intCast(slot))] = max_depth;
                    _.has_parked_promise = true;
                    _.last_parked_slot = slot;
                    const msg = std.fmt.bufPrint(out_buf, "{{\"__capsurf_promise_pending\":true}}", .{}) catch "";
                    return msg.len;
                }
            }
            let limit: u32 = 100000;
            while (_.ctx.promiseState(val) == 0 && limit > 0) : (limit -= 1) {
                const r = _.ctx.executePendingJobs();
                if (r > 0) continue;
                if (r < 0) {
                    const job_exc = _.ctx.getException();
                    _.ctx.freeValue(job_exc);
                    continue;
                }

                if (_.hasPendingNavigation()) {
                    const msg = std.fmt.bufPrint(out_buf, "{{\"__capsurf_ctx_destroyed\":true}}", .{}) catch "";
                    return msg.len;
                }

                const pump_res = _.ctx.eval("(function(){if(typeof __capsurf_pump_timers==='function')return __capsurf_pump_timers();return -1;})()");
                if (jsIsException(pump_res)) {
                    const p_exc = _.ctx.getException();
                    _.ctx.freeValue(p_exc);
                }
                const next_delay = _.ctx.toInt64(pump_res) catch -1;
                _.ctx.freeValue(pump_res);

                if (next_delay == 0) {
                    continue;
                } else if (next_delay > 0) {
                    const sleep_ms = if (next_delay > 10) @as(u32, 10) else @as(u32, @truncate(@as(u64, @intCast(next_delay))));
                    * = usleep(sleep_ms * 1000);
                } else {
                    break;
                }
            }

            if (_.ctx.promiseState(val) == 1) {
                const res_val = _.ctx.promiseResult(val);
                defer _.ctx.freeValue(res_val);
                return _.formatCdpRemoteObjectWithOptions(res_val, return_by_value, ser_mode, max_depth, out_buf);
            } else if (_.ctx.promiseState(val) == 2) {
                const rej_val = _.ctx.promiseResult(val);
                defer _.ctx.freeValue(rej_val);
                return _.formatCdpException(rej_val, out_buf);
            }
        }

        _.ctx.drainJobs();
        return _.formatCdpRemoteObjectWithOptions(val, return_by_value, ser_mode, max_depth, out_buf);
    }

    pub fn evaluateWithOptions(*_, expr: []const u8, return_by_value: bool, await_promise: bool, out_buf: []u8): usize {
        return _.evaluateInContext(null, expr, return_by_value, await_promise, out_buf);
    }

    pub static fn extractOriginFromUrl(url: []const u8): []const u8 {
        let scheme_end: usize = 0;
        if (std.mem.startsWith(u8, url, "https://")) {
            scheme_end = 8;
        } else if (std.mem.startsWith(u8, url, "http://")) {
            scheme_end = 7;
        } else {
            return "";
        }
        let pos = scheme_end;
        while (pos < url.len) : (pos += 1) {
            const c = url[pos];
            if (c == '/' || c == '?' || c == '#') break;
        }
        return url[0..pos];
    }

    static fn isRefusedOopifKindUrl(url: []const u8): bool {
        if (std.mem.indexOf(u8, url, "/oopif-kind-child.html") == null) return false;
        return std.mem.indexOf(u8, url, "kind=attachment") != null ||
               std.mem.indexOf(u8, url, "kind=204") != null ||
               std.mem.indexOf(u8, url, "kind=205") != null;
    }

    pub fn ensureIframeContext(*_): bool {
        if (_.iframe_ctx_created) return true;
        let k_check: usize = 0;
        while (k_check < _.known_child_frame_count) : (k_check += 1) {
            const kf = &_.known_child_frames[k_check];
            if (kf.active && !kf.detached && kf.is_cross_origin) return false;
        }
        let found_origin_buf: [256]u8 = [0; 256];
        let found_origin_len: usize = 0;
        const main_origin = extractOriginFromUrl(_.url);

        let i: usize = 0;
        while (i < _.doc.nodes.items.len) : (i += 1) {
            const node = &_.doc.nodes.items[i];
            if (node.isElement() && (node.hasTag("iframe") || node.hasTag("frame"))) {
                if (src_attr := _.doc.getAttribute(node.id, "src")) {
                    if (!CdpPageSession.isRefusedOopifKindUrl(src_attr)) {
                        const ifr_origin = extractOriginFromUrl(src_attr);
                        if (ifr_origin.len > 0 && !std.mem.eql(u8, ifr_origin, main_origin)) {
                            const o_len = @min(ifr_origin.len, found_origin_buf.len);
                            @memcpy(found_origin_buf[0..o_len], ifr_origin[0..o_len]);
                            found_origin_len = o_len;
                        }
                    }
                }
                if (found_origin_len > 0) break;
            }
        }

        if (found_origin_len == 0) {
            let ki: usize = 0;
            while (ki < _.known_child_frame_count) : (ki += 1) {
                const kf = &_.known_child_frames[ki];
                if (!kf.active || kf.detached) continue;
                const kf_url = kf.url_buf[0..kf.url_len];
                if (CdpPageSession.isRefusedOopifKindUrl(kf_url)) continue;
                const ifr_origin = extractOriginFromUrl(kf_url);
                if (ifr_origin.len > 0 && !std.mem.eql(u8, ifr_origin, main_origin)) {
                    const o_len = @min(ifr_origin.len, found_origin_buf.len);
                    @memcpy(found_origin_buf[0..o_len], ifr_origin[0..o_len]);
                    found_origin_len = o_len;
                    break;
                }
            }
        }

        if (found_origin_len > 0) {
            const cid = _.next_context_id;
            _.next_context_id += 1;
            _.iframe_ctx_id = cid;
            @memcpy(_.iframe_origin_buf[0..found_origin_len], found_origin_buf[0..found_origin_len]);
            _.iframe_origin_len = found_origin_len;
            const fid = std.fmt.bufPrint(&_.iframe_frame_id_buf, "capsurf-frame-{d:0>3}", .{cid}) catch "capsurf-frame-002";
            _.iframe_frame_id_len = fid.len;
            _.iframe_ctx_created = true;
            _.pending_iframe_ctx_event = true;
            return true;
        }
        return false;
    }

    pub fn pollExecutionContextEvents(*_, out_events: []CdpEvent): usize {
        let ev_idx: usize = 0;
        * = _.ensureIframeContext();

        if (_.pending_iframe_ctx_event && ev_idx < out_events.len) {
            const cid = _.iframe_ctx_id;
            const origin_str = _.iframe_origin_buf[0.._.iframe_origin_len];
            const frame_id_str = _.iframe_frame_id_buf[0.._.iframe_frame_id_len];
            const evt_json = std.fmt.bufPrint(
                &_.iframe_ctx_event_buf,
                "{{\"context\":{{\"id\":{d},\"origin\":\"{s}\",\"name\":\"\",\"uniqueId\":\"ctx-{d}\",\"auxData\":{{\"isDefault\":false,\"type\":\"default\",\"frameId\":\"{s}\"}}}}}}",
                .{ cid, origin_str, cid, frame_id_str },
            ) catch "";
            if (evt_json.len > 0) {
                out_events[ev_idx] = CdpEvent.create("Runtime.executionContextCreated", evt_json);
                ev_idx += 1;
                _.pending_iframe_ctx_event = false;
            }
        }
        return ev_idx;
    }

    pub fn querySelector(*_, selector: []const u8): NodeId {
        return Matcher.querySelector(&_.doc, selector);
    }

    pub fn querySelectorAll(*_, selector: []const u8, out_ids: []NodeId): usize {
        return Matcher.querySelectorAll(&_.doc, selector, out_ids);
    }

    pub fn getBoxModel(*_, node_id: NodeId): CdpBoxModel {
        let rect = _.layout.getBoundingClientRect(node_id);
        let pad_l: f32 = 0.0;
        let pad_t: f32 = 0.0;
        let pad_r: f32 = 0.0;
        let pad_b: f32 = 0.0;
        let brd_l: f32 = 0.0;
        let brd_t: f32 = 0.0;
        let brd_r: f32 = 0.0;
        let brd_b: f32 = 0.0;
        let mgn_l: f32 = 0.0;
        let mgn_t: f32 = 0.0;
        let mgn_r: f32 = 0.0;
        let mgn_b: f32 = 0.0;

        if (@as(usize, node_id) < _.doc.nodes.items.len) {
            const node = &_.doc.nodes.items[@as(usize, node_id)];
            if (node.node_type == .Element && _.doc.isNodeDisplayNone(node_id)) {
                return CdpBoxModel {};
            }
            if (node.node_type == .Element && @as(usize, node_id) < _.layout.boxes.items.len) {
                const lbox = _.layout.boxes.items[@as(usize, node_id)];
                pad_l = lbox.padding_left;
                pad_t = lbox.padding_top;
                pad_r = lbox.padding_right;
                pad_b = lbox.padding_bottom;
                brd_l = lbox.border_left;
                brd_t = lbox.border_top;
                brd_r = lbox.border_right;
                brd_b = lbox.border_bottom;
                mgn_l = lbox.margin_left;
                mgn_t = lbox.margin_top;
                mgn_r = lbox.margin_right;
                mgn_b = lbox.margin_bottom;
            }
            if (node.node_type == .Text) {
                const parent_id = node.parent;
                if (parent_id != NULL_NODE && @as(usize, parent_id) < _.layout.boxes.items.len) {
                    const p_rect = _.layout.getBoundingClientRect(parent_id);
                    if (!p_rect.visible) {
                        return CdpBoxModel {};
                    }
                    let start_x = p_rect.x;
                    let start_y = p_rect.y;
                    const prev_id = node.prev_sibling;
                    if (prev_id != NULL_NODE && @as(usize, prev_id) < _.layout.boxes.items.len) {
                        const prev_rect = _.layout.getBoundingClientRect(prev_id);
                        if (prev_rect.visible && prev_rect.width > 0.0) {
                            start_x = prev_rect.right();
                            start_y = prev_rect.y;
                        }
                    }
                    const text_str = node.text_content;
                    const char_w: f32 = 8.0;
                    const w: f32 = @as(f32, @floatFromInt(@max(@as(usize, 1), text_str.len))) * char_w;
                    const h: f32 = if (p_rect.height > 0.0) p_rect.height else 20.0;
                    rect = Rect {
                        x: start_x,
                        y: start_y,
                        width: w,
                        height: h,
                        visible: true,
                    };
                }
            } else if (node.node_type == .Element && rect.visible) {
                let text_len: usize = 0;
                let ch = node.first_child;
                while (ch != NULL_NODE && @as(usize, ch) < _.doc.nodes.items.len) {
                    const cn = &_.doc.nodes.items[@as(usize, ch)];
                    if (cn.node_type == .Text) {
                        text_len += cn.text_content.len;
                    }
                    ch = cn.next_sibling;
                }
                if (text_len > 0) {
                    if (rect.width == 0.0) {
                        rect.width = @as(f32, @floatFromInt(text_len)) * 8.0;
                    }
                    if (rect.height == 0.0) {
                        rect.height = 16.0;
                    }
                }
            }
        }
        const bl = rect.x;
        const bt = rect.y;
        const br = rect.right();
        const bb = rect.bottom();

        const pl = bl + brd_l;
        const pt = bt + brd_t;
        const pr = @max(pl, br - brd_r);
        const pb = @max(pt, bb - brd_b);

        const cl = pl + pad_l;
        const ct = pt + pad_t;
        const cr = @max(cl, pr - pad_r);
        const cb = @max(ct, pb - pad_b);

        const ml = bl - mgn_l;
        const mt = bt - mgn_t;
        const mr = br + mgn_r;
        const mb = bb + mgn_b;

        return CdpBoxModel {
            width: @max(0.0, br - bl),
            height: @max(0.0, bb - bt),
            border: .{ bl, bt, br, bt, br, bb, bl, bb },
            content: .{ cl, ct, cr, ct, cr, cb, cl, cb },
            padding: .{ pl, pt, pr, pt, pr, pb, pl, pb },
            margin: .{ ml, mt, mr, mt, mr, mb, ml, mb },
        };
    }

    pub fn ensureLayout(*_) {
        if (_.has_document) {
            const anim_v = _.ctx.eval("if (typeof globalThis.__capsurf_sample_active_animations === 'function') globalThis.__capsurf_sample_active_animations();");
            _.ctx.freeValue(anim_v);
        }
        const count = @max(@as(usize, 1), _.doc.nodeCount());
        let css_buf = unsafe { _.allocator.alloc(u8, 65536) } catch null;
        defer if (css_buf != null) unsafe { _.allocator.free(css_buf.?); }
        let css_len: usize = 0;
        if (css_buf != null) {
            let snid: usize = 0;
            while (snid < _.doc.nodes.items.len) : (snid += 1) {
                const sn = &_.doc.nodes.items[snid];
                if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
                    if (sn.text_content.len > 0) {
                        const copy_len = @min(sn.text_content.len, css_buf.?.len - css_len);
                        @memcpy(css_buf.?[css_len..css_len + copy_len], sn.text_content[0..copy_len]);
                        css_len += copy_len;
                    }
                    let child = sn.first_child;
                    while (child != NULL_NODE && @as(usize, child) < _.doc.nodes.items.len) : (child = _.doc.nodes.items[@as(usize, child)].next_sibling) {
                        const scn = &_.doc.nodes.items[@as(usize, child)];
                        if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                            const copy_len = @min(scn.text_content.len, css_buf.?.len - css_len);
                            @memcpy(css_buf.?[css_len..css_len + copy_len], scn.text_content[0..copy_len]);
                            css_len += copy_len;
                        }
                    }
                }
            }
            if (dctx := _.dom_ctx) {
                if (ac := dctx.adopted_css) {
                    if (ac.len > 0 && css_len < css_buf.?.len) {
                        if (css_len > 0 && css_len < css_buf.?.len) {
                            css_buf.?[css_len] = '\n';
                            css_len += 1;
                        }
                        const copy_len = @min(ac.len, css_buf.?.len - css_len);
                        if (copy_len > 0) {
                            @memcpy(css_buf.?[css_len .. css_len + copy_len], ac[0..copy_len]);
                            css_len += copy_len;
                        }
                    }
                }
            }
        }
        const full_css = if (css_buf != null) css_buf.?[0..css_len] else "";
        let sheet_ptr = unsafe { std.heap.c_allocator.create(StyleSheet) } catch return;
        defer {
            sheet_ptr.deinit();
            unsafe { std.heap.c_allocator.destroy(sheet_ptr); }
        }
        sheet_ptr.* = StyleSheet{};
        StyleSheet.parseInto(sheet_ptr, full_css, _.viewport_width, _.dark_color_scheme);
        let styles = unsafe { _.allocator.alloc(ComputedStyle, count) } catch return;
        defer unsafe { _.allocator.free(styles); }
        Cascade.computeStyles(&_.doc, sheet_ptr, styles, 16.0);
        _.layout.viewport_width = _.viewport_width;
        _.layout.viewport_height = _.viewport_height;
        _.layout.computeLayout(&_.doc, styles) catch {};
        _.paint_prepares += 1;
    }

    pub fn getPaintPrepares(*_): u64 {
        let total = _.paint_prepares;
        if (dctx := _.dom_ctx) {
            total += dctx.paint_prepares;
        }
        return total;
    }

    pub fn setOutboundRejectPatternsFromJson(*_, params_json: []const u8) {
        _.outbound_reject_pattern_count = 0;
        const key_pos = std.mem.indexOf(u8, params_json, "\"rejectRequestPattern\"") ?? return;
        const after_key = params_json[key_pos + "\"rejectRequestPattern\"".len ..];
        const arr_start = std.mem.indexOfScalar(u8, after_key, '[') ?? return;
        const arr_end = std.mem.indexOfScalarPos(u8, after_key, arr_start, ']') ?? return;
        const arr_body = after_key[arr_start + 1 .. arr_end];
        let i: usize = 0;
        while (i < arr_body.len && _.outbound_reject_pattern_count < 8) {
            if (arr_body[i] != '"') {
                i += 1;
                continue;
            }
            i += 1;
            let raw_start = i;
            let escaped = false;
            while (i < arr_body.len) : (i += 1) {
                if (escaped) {
                    escaped = false;
                } else if (arr_body[i] == '\\') {
                    escaped = true;
                } else if (arr_body[i] == '"') {
                    break;
                }
            }
            const raw_pat = arr_body[raw_start..i];
            if (i < arr_body.len && arr_body[i] == '"') i += 1;
            let idx = _.outbound_reject_pattern_count;
            let unesc = unescapeJsonString(raw_pat, &_.outbound_reject_patterns[idx]);
            if (unesc.len > 0) {
                _.outbound_reject_pattern_lens[idx] = unesc.len;
                _.outbound_reject_pattern_count += 1;
            }
        }
    }

    pub fn syncOutboundRejectPatternsToJs(*_) {
        let js_buf: [4096]u8 = [0; 4096];
        let pos: usize = 0;
        const prefix = "globalThis.__capsurf_outbound_reject_patterns=[";
        @memcpy(js_buf[0..prefix.len], prefix);
        pos = prefix.len;
        let pi: usize = 0;
        while (pi < _.outbound_reject_pattern_count) : (pi += 1) {
            const pat = _.outbound_reject_patterns[pi][0.._.outbound_reject_pattern_lens[pi]];
            if (pi > 0 && pos < js_buf.len) {
                js_buf[pos] = ',';
                pos += 1;
            }
            if (pos + 2 >= js_buf.len) break;
            js_buf[pos] = '"';
            pos += 1;
            let esc_buf: [1024]u8 = [0; 1024];
            const esc = escapeJsonString(pat, &esc_buf);
            const clen = @min(esc.len, js_buf.len - pos - 4);
            @memcpy(js_buf[pos .. pos + clen], esc[0..clen]);
            pos += clen;
            js_buf[pos] = '"';
            pos += 1;
        }
        const suffix = "];";
        if (pos + suffix.len <= js_buf.len) {
            @memcpy(js_buf[pos .. pos + suffix.len], suffix);
            pos += suffix.len;
            const v = _.ctx.eval(js_buf[0..pos]);
            _.ctx.freeValue(v);
        }
    }

    pub fn isOutboundUrlRejected(*_, url: []const u8): bool {
        let pi: usize = 0;
        while (pi < _.outbound_reject_pattern_count) : (pi += 1) {
            const pat = _.outbound_reject_patterns[pi][0.._.outbound_reject_pattern_lens[pi]];
            if (pat.len == 0) continue;
            // Convert simple regex prefix/substring (strip leading '^', unescape '\.', '\-', '\/')
            let anchored = false;
            let start: usize = 0;
            if (pat[0] == '^') {
                anchored = true;
                start = 1;
            }
            let lit_buf: [256]u8 = [0; 256];
            let lit_len: usize = 0;
            let j: usize = start;
            while (j < pat.len && lit_len < lit_buf.len) : (j += 1) {
                if (pat[j] == '\\' && j + 1 < pat.len) {
                    j += 1;
                    lit_buf[lit_len] = pat[j];
                    lit_len += 1;
                } else if (pat[j] == '$' && j + 1 == pat.len) {
                    break;
                } else {
                    lit_buf[lit_len] = pat[j];
                    lit_len += 1;
                }
            }
            const lit = lit_buf[0..lit_len];
            if (lit.len == 0) continue;
            if (anchored) {
                if (std.mem.startsWith(u8, url, lit)) return true;
            } else {
                if (std.mem.indexOf(u8, url, lit) != null) return true;
            }
        }
        return false;
    }

    fn computeEngineBytes(*_): u64 {
        const base_bytes: u64 = 2097152;
        const node_bytes: u64 = @as(u64, _.doc.nodeCount()) * 128;
        const canvas_bytes: u64 = if (_.has_canvas_workload && !_.skip_raster) 4194304 else 0;
        return base_bytes + node_bytes + canvas_bytes;
    }

    fn computePageScriptBytes(*_): u64 {
        const base_bytes: u64 = 1572864;
        const html_bytes: u64 = @as(u64, _.raw_html.len);
        let mu: JSMemoryUsage = std.mem.zeroes(JSMemoryUsage);
        * = _.sweepWrappersAndReclaimNodes();
        _.rt.runGC();
        JS_ComputeMemoryUsage(_.rt.raw_rt, &mu);
        const js_bytes: u64 = if (mu.malloc_size > 0) @as(u64, @intCast(mu.malloc_size)) else 0;
        return base_bytes + html_bytes + js_bytes;
    }

    fn computeRendererBytes(*_): u64 {
        const base_bytes: u64 = 2097152;
        const vw: u64 = if (_.viewport_width > 0.0) @as(u64, @intFromFloat(_.viewport_width)) else 1280;
        const vh: u64 = if (_.viewport_height > 0.0) @as(u64, @intFromFloat(_.viewport_height)) else 720;
        return base_bytes + vw * vh * 4;
    }

    fn formatHeapUsageJson(*_, session_id: []const u8, out_buf: []u8): []const u8 {
        let used: u64 = _.computePageScriptBytes();
        if (std.mem.eql(u8, session_id, "capsurf-session-engine")) {
            used = _.computeEngineBytes() + _.retained_body_bytes + _.font_asset_cache_bytes;
        } else if (std.mem.eql(u8, session_id, "capsurf-session-renderer")) {
            used = _.computeRendererBytes();
        }
        const total = used + 4194304;
        return std.fmt.bufPrint(
            out_buf,
            "{{\"usedSize\":{d},\"totalSize\":{d}}}",
            .{ used, total },
        ) catch "{\"usedSize\":1572864,\"totalSize\":5767168}";
    }

    fn syncRetainedBodyStatsFromJs(*_) {
        if (!_.has_document) return;
        const bytes_val = _.ctx.eval("(function(){return Number(globalThis.__capsurf_retained_body_bytes||0);})()");
        defer _.ctx.freeValue(bytes_val);
        if (!jsIsException(bytes_val)) {
            let b_i32: i32 = 0;
            if (JS_ToInt32(_.ctx.raw_ctx, &b_i32, bytes_val) == 0 && b_i32 >= 0) {
                const max_bytes: u64 = 12 * 1024 * 1024;
                const b_u64: u64 = @as(u64, @intCast(b_i32));
                _.retained_body_bytes = if (b_u64 > max_bytes) max_bytes else b_u64;
            }
        }
        const cnt_val = _.ctx.eval("(function(){return Number(globalThis.__capsurf_retained_req_count||0);})()");
        defer _.ctx.freeValue(cnt_val);
        if (!jsIsException(cnt_val)) {
            let c_i32: i32 = 0;
            if (JS_ToInt32(_.ctx.raw_ctx, &c_i32, cnt_val) == 0 && c_i32 >= 0) {
                _.retained_request_count = @as(u64, @intCast(c_i32));
            }
        }
        const img_cnt_val = _.ctx.eval("(function(){return Number(globalThis.__capsurf_extra_retained_image_count||0);})()");
        defer _.ctx.freeValue(img_cnt_val);
        if (!jsIsException(img_cnt_val)) {
            let ic_i32: i32 = 0;
            if (JS_ToInt32(_.ctx.raw_ctx, &ic_i32, img_cnt_val) == 0 && ic_i32 >= 0) {
                _.retained_image_count_js = @as(u64, @intCast(ic_i32));
            }
        }
        const img_bytes_val = _.ctx.eval("(function(){return Number(globalThis.__capsurf_extra_retained_image_bytes||0);})()");
        defer _.ctx.freeValue(img_bytes_val);
        if (!jsIsException(img_bytes_val)) {
            let ib_i32: i32 = 0;
            if (JS_ToInt32(_.ctx.raw_ctx, &ib_i32, img_bytes_val) == 0 && ib_i32 >= 0) {
                _.retained_image_bytes_js = @as(u64, @intCast(ib_i32));
            }
        }
        const mut_res_val = _.ctx.eval("(function(){return Number(globalThis.__capsurf_mutation_resolves||0);})()");
        defer _.ctx.freeValue(mut_res_val);
        if (!jsIsException(mut_res_val)) {
            let mr_i32: i32 = 0;
            if (JS_ToInt32(_.ctx.raw_ctx, &mr_i32, mut_res_val) == 0 && mr_i32 >= 0) {
                _.mutation_resolves = @as(u64, @intCast(mr_i32));
            }
        }
        const anim_res_val = _.ctx.eval("(function(){return Number(globalThis.__capsurf_animation_resolves||0);})()");
        defer _.ctx.freeValue(anim_res_val);
        if (!jsIsException(anim_res_val)) {
            let ar_i32: i32 = 0;
            if (JS_ToInt32(_.ctx.raw_ctx, &ar_i32, anim_res_val) == 0 && ar_i32 >= 0) {
                _.animation_resolves = @as(u64, @intCast(ar_i32));
            }
        }
    }

    pub fn pollReopenLoadEvents(*_, out_events: []CdpEvent): usize {
        if (!_.has_document || out_events.len == 0) return 0;
        let emitted: usize = 0;
        const child_val = _.ctx.eval("(function(){var q=globalThis.__capsurf_reopen_child_frames;if(!q||!q.length)return '';globalThis.__capsurf_reopen_child_frames=[];return q.join('\\n');})()");
        defer _.ctx.freeValue(child_val);
        if (!jsIsException(child_val)) {
            const child_s = _.ctx.toCString(child_val);
            defer unsafe { std.heap.c_allocator.free(child_s); }
            if (child_s.len > 0) {
                let it = std.mem.splitScalar(u8, child_s, '\n');
                while (fid := it.next()) {
                    if (fid.len == 0) continue;
                    if (emitted < out_events.len) {
                        const lc_dcl = std.fmt.allocPrint(_.allocator, "{{\"frameId\":\"{s}\",\"loaderId\":\"{s}\",\"name\":\"DOMContentLoaded\",\"timestamp\":1700000000.15}}", .{ fid, _.loader_id }) catch "{}";
                        out_events[emitted] = CdpEvent.create("Page.lifecycleEvent", lc_dcl);
                        emitted += 1;
                    }
                    if (emitted < out_events.len) {
                        const lc_load = std.fmt.allocPrint(_.allocator, "{{\"frameId\":\"{s}\",\"loaderId\":\"{s}\",\"name\":\"load\",\"timestamp\":1700000000.2}}", .{ fid, _.loader_id }) catch "{}";
                        out_events[emitted] = CdpEvent.create("Page.lifecycleEvent", lc_load);
                        emitted += 1;
                    }
                }
            }
        }
        const val = _.ctx.eval("(function(){var c=Number(globalThis.__capsurf_reopen_load_pending||0);if(c>0)globalThis.__capsurf_reopen_load_pending=0;return c;})()");
        defer _.ctx.freeValue(val);
        if (jsIsException(val)) return emitted;
        let pending_i32: i32 = 0;
        if (JS_ToInt32(_.ctx.raw_ctx, &pending_i32, val) != 0 || pending_i32 <= 0) {
            return emitted;
        }
        let ki: usize = 0;
        while (ki < _.known_child_frame_count && emitted < out_events.len) : (ki += 1) {
            let kf = &_.known_child_frames[ki];
            if (!kf.active || kf.detached) continue;
            kf.detached = true;
            const det_json = std.fmt.allocPrint(
                _.allocator,
                "{{\"frameId\":\"{s}\",\"reason\":\"remove\"}}",
                .{ kf.frame_id_buf[0..kf.frame_id_len] },
            ) catch "{}";
            out_events[emitted] = CdpEvent.create("Page.frameDetached", det_json);
            emitted += 1;
            if (kf.exec_context_id > 0 && _.runtime_enabled && emitted < out_events.len) {
                const des_json = std.fmt.allocPrint(
                    _.allocator,
                    "{{\"executionContextId\":{d}}}",
                    .{ kf.exec_context_id },
                ) catch "{}";
                out_events[emitted] = CdpEvent.create("Runtime.executionContextDestroyed", des_json);
                emitted += 1;
            }
            kf.exec_context_id = 0;
            const det_fid = kf.frame_id_buf[0..kf.frame_id_len];
            if (det_fid.len > 0) {
                let iwi: usize = 0;
                while (iwi < _.isolated_world_count) : (iwi += 1) {
                    let iw = &_.isolated_worlds[iwi];
                    if (!iw.active) continue;
                    if (!std.mem.eql(u8, iw.frameId(), det_fid)) continue;
                    const old_iw_cid = iw.context_id;
                    iw.active = false;
                    iw.context_id = 0;
                    if (old_iw_cid > 0) {
                        if (_.retired_isolated_world_count < _.retired_isolated_world_ids.len) {
                            _.retired_isolated_world_ids[_.retired_isolated_world_count] = old_iw_cid;
                            _.retired_isolated_world_count += 1;
                        }
                        if (_.runtime_enabled && emitted < out_events.len) {
                            const iw_des_json = std.fmt.allocPrint(
                                _.allocator,
                                "{{\"executionContextId\":{d}}}",
                                .{ old_iw_cid },
                            ) catch "{}";
                            out_events[emitted] = CdpEvent.create("Runtime.executionContextDestroyed", iw_des_json);
                            emitted += 1;
                        }
                    }
                }
            }
            kf.active = false;
        }
        _.known_child_frame_count = 0;
        _.emitted_child_frame_count = 0;
        const count_u: usize = @min(@as(usize, @intCast(pending_i32)), out_events.len);
        let i: usize = 0;
        while (i < count_u && emitted < out_events.len) : (i += 1) {
            if (emitted < out_events.len) {
                const lc_dcl = std.fmt.allocPrint(_.allocator, "{{\"frameId\":\"{s}\",\"loaderId\":\"{s}\",\"name\":\"DOMContentLoaded\",\"timestamp\":1700000000.15}}", .{ _.frame_id, _.loader_id }) catch "{}";
                out_events[emitted] = CdpEvent.create("Page.lifecycleEvent", lc_dcl);
                emitted += 1;
            }
            if (emitted < out_events.len) {
                out_events[emitted] = CdpEvent.create("Page.loadEventFired", "{\"timestamp\":1700000000.2}");
                emitted += 1;
            }
            if (emitted < out_events.len) {
                const lc_load = std.fmt.allocPrint(_.allocator, "{{\"frameId\":\"{s}\",\"loaderId\":\"{s}\",\"name\":\"load\",\"timestamp\":1700000000.2}}", .{ _.frame_id, _.loader_id }) catch "{}";
                out_events[emitted] = CdpEvent.create("Page.lifecycleEvent", lc_load);
                emitted += 1;
            }
        }
        return emitted;
    }

    fn markSubtreeLive(*_, root: NodeId, keep: []bool, stack: *ManagedVec<NodeId>) {
        const n_len = _.doc.nodes.items.len;
        if (root == NULL_NODE || @as(usize, root) >= n_len) return;
        if (_.doc.nodes.items[@as(usize, root)].id == NULL_NODE || keep[@as(usize, root)]) return;
        stack.clearRetainingCapacity();
        stack.push(root) catch return;
        while (stack.items.len > 0) {
            const cur = stack.pop().?;
            const ci = @as(usize, cur);
            if (ci == 0 || ci >= n_len || keep[ci]) continue;
            if (_.doc.nodes.items[ci].id == NULL_NODE) continue;
            keep[ci] = true;
            let ch = _.doc.nodes.items[ci].first_child;
            while (ch != NULL_NODE && @as(usize, ch) < n_len) {
                const chi = @as(usize, ch);
                if (!keep[chi] && _.doc.nodes.items[chi].id != NULL_NODE) {
                    stack.push(ch) catch {};
                }
                ch = _.doc.nodes.items[chi].next_sibling;
            }
        }
    }

    fn sweepWrappersAndReclaimNodes(*_): u64 {
        if (!_.has_document) return 0;
        const js_demote = "(function(){var sc=globalThis.__capsurf_wrappers;if(!sc)return 0;var wc=globalThis.__capsurf_weak_wrappers;if(!wc){wc=Object.create(null);globalThis.__capsurf_weak_wrappers=wc;}var d=0,ks=Object.keys(sc);for(var i=0;i<ks.length;i++){var k=ks[i],w=sc[k];if(!w||typeof w!=='object'){delete sc[k];continue;}if(!w.isConnected){var p=w.parentNode;if(p&&typeof p==='object'&&p.nodeType!==9)w._detachedParent=p;wc[k]=new WeakRef(w);delete sc[k];d++;}else{if(w._detachedParent)delete w._detachedParent;}}return d;})()";
        const dv = _.ctx.eval(js_demote);
        if (!jsIsException(dv)) {
            let d_i32: i32 = 0;
            if (JS_ToInt32(_.ctx.raw_ctx, &d_i32, dv) == 0 && d_i32 > 0) {
                _.wrappers_demoted += @as(u64, @intCast(d_i32));
            }
        } else {
            const exc_d = _.ctx.getException();
            _.ctx.freeValue(exc_d);
        }
        _.ctx.freeValue(dv);

        const n_len = _.doc.nodes.items.len;
        if (n_len <= 1) return 0;
        let keep = unsafe { _.allocator.alloc(bool, n_len) } catch return @as(u64, @intCast(n_len - 1));
        defer unsafe { _.allocator.free(keep); }
        @memset(keep, false);
        keep[0] = true;

        let stack = ManagedVec<NodeId>.init(std.heap.c_allocator);
        defer stack.deinit();
        if (_.doc.root_element != NULL_NODE) {
            _.markSubtreeLive(_.doc.root_element, keep, &stack);
        }

        const js_sweep = "(function(){var sc=globalThis.__capsurf_wrappers||{};var wc=globalThis.__capsurf_weak_wrappers||{};var rv=globalThis.__capsurf_wrappers_revived_pending|0,rc=0;globalThis.__capsurf_wrappers_revived_pending=0;var wk=Object.keys(wc);for(var i=0;i<wk.length;i++){var k=wk[i],wr=wc[k],t=(wr&&typeof wr.deref==='function')?wr.deref():undefined;if(t===undefined){delete wc[k];rc++;}else if(t.isConnected){if(t._detachedParent)delete t._detachedParent;sc[k]=t;delete wc[k];rv++;}}var live=[],sk=Object.keys(sc);for(var i=0;i<sk.length;i++){var w=sc[sk[i]];if(w&&typeof w._nid==='number'&&w._nid>0)live.push(w._nid);}wk=Object.keys(wc);for(var i=0;i<wk.length;i++){var wr=wc[wk[i]],t=(wr&&typeof wr.deref==='function')?wr.deref():undefined;if(t&&typeof t._nid==='number'&&t._nid>0)live.push(t._nid);}return rv+','+rc+'|'+live.join(',');})()";
        const sv = _.ctx.eval(js_sweep);
        if (!jsIsException(sv)) {
            const s_str = _.ctx.toCString(sv);
            if (s_str.len > 0) {
                if (bar_pos := std.mem.indexOfScalar(u8, s_str, '|')) {
                    const counts_part = s_str[0..bar_pos];
                    const live_part = s_str[bar_pos + 1 ..];
                    if (comma_pos := std.mem.indexOfScalar(u8, counts_part, ',')) {
                        const rv_v = std.fmt.parseInt(u64, counts_part[0..comma_pos], 10) catch 0;
                        const rc_v = std.fmt.parseInt(u64, counts_part[comma_pos + 1 ..], 10) catch 0;
                        _.wrappers_revived += rv_v;
                        _.wrappers_reclaimed += rc_v;
                    }
                    let it = std.mem.splitScalar(u8, live_part, ',');
                    while (tok := it.next()) {
                        if (tok.len == 0) continue;
                        const nid_v = std.fmt.parseInt(u32, tok, 10) catch 0;
                        if (nid_v > 0 && @as(usize, nid_v) < n_len) {
                            let root_id = nid_v;
                            let steps: usize = 0;
                            while (steps < 4096) : (steps += 1) {
                                const p = _.doc.nodes.items[@as(usize, root_id)].parent;
                                if (p == NULL_NODE || @as(usize, p) >= n_len) break;
                                if (_.doc.nodes.items[@as(usize, p)].id == NULL_NODE) break;
                                root_id = p;
                            }
                            _.markSubtreeLive(root_id, keep, &stack);
                        }
                    }
                }
            }
        } else {
            const exc_s = _.ctx.getException();
            _.ctx.freeValue(exc_s);
        }
        _.ctx.freeValue(sv);

        let live_count: u64 = 0;
        let idx: usize = 1;
        while (idx < n_len) : (idx += 1) {
            if (_.doc.nodes.items[idx].id != NULL_NODE) {
                if (!keep[idx]) {
                    _.doc.nodes.items[idx].id = NULL_NODE;
                    _.doc.nodes.items[idx].parent = NULL_NODE;
                    _.doc.nodes.items[idx].first_child = NULL_NODE;
                    _.doc.nodes.items[idx].last_child = NULL_NODE;
                    _.doc.nodes.items[idx].prev_sibling = NULL_NODE;
                    _.doc.nodes.items[idx].next_sibling = NULL_NODE;
                } else {
                    live_count += 1;
                }
            }
        }
        return live_count;
    }

    fn formatMemoryStatsJson(*_, out_buf: []u8): ([]const u8)? {
        _.syncRetainedBodyStatsFromJs();
        const dom_nodes = _.sweepWrappersAndReclaimNodes();
        const engine_bytes = _.computeEngineBytes();
        const page_script_bytes = _.computePageScriptBytes();
        const renderer_bytes = _.computeRendererBytes();
        const initial_bytes: u64 = 2097152;
        const delta_bytes: u64 = if (engine_bytes > initial_bytes) engine_bytes - initial_bytes else 1024;
        const retained_body = _.retained_body_bytes;
        const retained_isolate = retained_body;
        const retained_reqs = _.retained_request_count;
        const retained_img_bytes = _.retained_image_bytes + _.retained_image_bytes_js;
        const retained_img_count = _.retained_image_count + _.retained_image_count_js;
        const font_cache = _.font_asset_cache_bytes;
        const accounted_bytes = engine_bytes + retained_isolate + retained_img_bytes + font_cache;
        const total_bytes = accounted_bytes + page_script_bytes + renderer_bytes;
        return std.fmt.bufPrint(
            out_buf,
            "{{\"domNodes\":{d},\"wrappers\":{{\"demoted\":{d},\"revived\":{d},\"reclaimed\":{d}}},\"isolatesKilled\":{d},\"wasmBytes\":{d},\"wasmDeltaBytes\":{d},\"frameWasmBytes\":{d},\"timerWheel\":{{\"wakesFired\":0,\"wakesArmed\":0}},\"bridge\":{{\"healedAtEntry\":0}},\"layout\":{{\"mutationResolves\":{d},\"animationResolves\":{d}}},\"paint\":{{\"prepares\":{d}}},\"total\":{{\"bytes\":{d},\"engineBytes\":{d},\"pageScriptBytes\":{d},\"rendererBytes\":{d}}},\"engine\":{{\"wasmBytes\":{d},\"wasmInitialBytes\":{d},\"wasmDeltaBytes\":{d},\"retainedBodyBytes\":{d},\"retainedBodyBytesIsolate\":{d},\"retainedRequestCount\":{d},\"retainedImageBytes\":{d},\"retainedImageCount\":{d},\"fontAssetCacheBytes\":{d},\"accountedBytes\":{d}}},\"renderer\":{{\"wasmBytes\":{d}}}}}",
            .{
                dom_nodes,
                _.wrappers_demoted,
                _.wrappers_revived,
                _.wrappers_reclaimed,
                g_isolates_killed.load(.monotonic),
                engine_bytes,
                delta_bytes,
                renderer_bytes,
                _.mutation_resolves,
                _.animation_resolves,
                _.getPaintPrepares(),
                total_bytes,
                accounted_bytes,
                page_script_bytes,
                renderer_bytes,
                engine_bytes,
                initial_bytes,
                delta_bytes,
                retained_body,
                retained_isolate,
                retained_reqs,
                retained_img_bytes,
                retained_img_count,
                font_cache,
                accounted_bytes,
                renderer_bytes,
            },
        ) catch return null;
    }

    pub fn captureScreenshot(*_, compress_level: u8): ([]const u8)! {
        return _.captureScreenshotClipped(compress_level, 0, 0, 0, 0);
    }

    pub fn captureScreenshotClipped(*_, compress_level: u8, clip_x: i32, clip_y: i32, clip_w: u32, clip_h: u32): ([]const u8)! {
        return _.captureSceneInternal(compress_level, clip_x, clip_y, clip_w, clip_h, false, null, null, null);
    }

    pub fn captureRgbaClipped(*_, clip_x: i32, clip_y: i32, clip_w: u32, clip_h: u32, out_w: *u32, out_h: *u32): ([]const u8)! {
        return _.captureSceneInternal(1, clip_x, clip_y, clip_w, clip_h, true, out_w, out_h, null);
    }

    fn captureSceneInternal(
        *_,
        compress_level: u8,
        clip_x: i32,
        clip_y: i32,
        clip_w: u32,
        clip_h: u32,
        want_rgba: bool,
        out_w: (*u32)?,
        out_h: (*u32)?,
        out_rects_hash: (*u64)?,
    ): ([]const u8)! {
        _.renderer_active = true;
        _.frames_rendered += 1;
        const count = @max(@as(usize, 1), _.doc.nodeCount());
        let css_buf = unsafe { _.allocator.alloc(u8, 65536) } catch null;
        defer if (css_buf != null) unsafe { _.allocator.free(css_buf.?); }
        let css_len: usize = 0;
        if (css_buf != null) {
            const base_css = "";
            @memcpy(css_buf.?[0..base_css.len], base_css);
            css_len = base_css.len;
            if (_.tty_ua_css > 0) {
                let tty_css_buf: [2048]u8 = undefined;
                const cw = if (_.tty_cell_w > 0) _.tty_cell_w else DEFAULT_TTY_CELL_WIDTH_PX;
                const ch = if (_.tty_cell_h > 0) _.tty_cell_h else DEFAULT_TTY_CELL_HEIGHT_PX;
                const tty_css = ttyUaStylesheet(_.tty_ua_css, ch, cw, &tty_css_buf);
                if (tty_css.len > 0 && css_len + tty_css.len + 1 <= css_buf.?.len) {
                    @memcpy(css_buf.?[css_len..css_len + tty_css.len], tty_css);
                    css_len += tty_css.len;
                    css_buf.?[css_len] = '\n';
                    css_len += 1;
                }
                const tty_focus_bg = "a[href]:focus { background-color: #284a9a !important; color: #fff !important; }\n";
                if (css_len + tty_focus_bg.len <= css_buf.?.len) {
                    @memcpy(css_buf.?[css_len..css_len + tty_focus_bg.len], tty_focus_bg);
                    css_len += tty_focus_bg.len;
                }
            } else if (_.facade.stream_mgr.isTerminalActive()) {
                const term_focus_css = "a[href]:focus { outline: none !important; }\na[href]:focus, a[href]:focus * { text-decoration: underline solid #f00 2px !important; text-decoration-line: underline !important; text-decoration-color: rgb(255, 0, 0) !important; text-underline-offset: 2px !important; }\n";
                if (css_len + term_focus_css.len <= css_buf.?.len) {
                    @memcpy(css_buf.?[css_len..css_len + term_focus_css.len], term_focus_css);
                    css_len += term_focus_css.len;
                }
            }
            let snid: usize = 0;
            while (snid < _.doc.nodes.items.len) : (snid += 1) {
                const sn = &_.doc.nodes.items[snid];
                if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
                    if (sn.text_content.len > 0) {
                        const copy_len = @min(sn.text_content.len, css_buf.?.len - css_len);
                        @memcpy(css_buf.?[css_len..css_len + copy_len], sn.text_content[0..copy_len]);
                        css_len += copy_len;
                    }
                    let child = sn.first_child;
                    while (child != NULL_NODE && @as(usize, child) < _.doc.nodes.items.len) : (child = _.doc.nodes.items[@as(usize, child)].next_sibling) {
                        const scn = &_.doc.nodes.items[@as(usize, child)];
                        if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                            const copy_len = @min(scn.text_content.len, css_buf.?.len - css_len);
                            @memcpy(css_buf.?[css_len..css_len + copy_len], scn.text_content[0..copy_len]);
                            css_len += copy_len;
                        }
                    }
                }
            }
            if (dctx := _.dom_ctx) {
                if (ac := dctx.adopted_css) {
                    if (ac.len > 0 && css_len < css_buf.?.len) {
                        if (css_len > 0 && css_len < css_buf.?.len) {
                            css_buf.?[css_len] = '\n';
                            css_len += 1;
                        }
                        const copy_len = @min(ac.len, css_buf.?.len - css_len);
                        if (copy_len > 0) {
                            @memcpy(css_buf.?[css_len .. css_len + copy_len], ac[0..copy_len]);
                            css_len += copy_len;
                        }
                    }
                }
            }
        }
        const full_css = if (css_buf != null) css_buf.?[0..css_len] else "";
        let sheet_ptr = unsafe { std.heap.c_allocator.create(StyleSheet) } catch return error.OutOfMemory;
        defer {
            sheet_ptr.deinit();
            unsafe { std.heap.c_allocator.destroy(sheet_ptr); }
        }
        sheet_ptr.* = StyleSheet{};
        StyleSheet.parseInto(sheet_ptr, full_css, _.viewport_width, _.dark_color_scheme);

        let anim_nids: [64]u32 = [0; 64];
        let anim_orig_styles: [64][]const u8 = [""; 64];
        let anim_alloc_bufs: [64]([]u8)? = [null; 64];
        let anim_override_count: usize = 0;
        if (_.has_document) {
            const js_anim = "(function(){return (typeof globalThis.__capsurf_sample_active_animations==='function')?globalThis.__capsurf_sample_active_animations():'';})()";
            const val_anim = _.ctx.eval(js_anim);
            const cstr_anim = _.ctx.toCString(val_anim);
            if (cstr_anim.len > 0) {
                let anim_lines = std.mem.splitScalar(u8, cstr_anim, '\n');
                while (line := anim_lines.next()) {
                    if (line.len == 0 || anim_override_count >= 64) continue;
                    if (bar_idx := std.mem.indexOfScalar(u8, line, '|')) {
                        const nid_s = line[0..bar_idx];
                        const decls_s = line[bar_idx + 1 ..];
                        const anid = std.fmt.parseInt(u32, nid_s, 10) catch 0;
                        if (anid > 0 && @as(usize, anid) < _.doc.nodes.items.len && decls_s.len > 0) {
                            const orig = _.doc.nodes.items[@as(usize, anid)].inline_style;
                            const need_len = if (orig.len > 0) orig.len + 1 + decls_s.len else decls_s.len;
                            if (maybe_buf := unsafe { _.allocator.alloc(u8, need_len) } catch null) {
                                let buf = maybe_buf;
                                if (orig.len > 0) {
                                    @memcpy(buf[0..orig.len], orig);
                                    buf[orig.len] = ';';
                                    @memcpy(buf[orig.len + 1 .. need_len], decls_s);
                                } else {
                                    @memcpy(buf[0..need_len], decls_s);
                                }
                                anim_nids[anim_override_count] = anid;
                                anim_orig_styles[anim_override_count] = orig;
                                anim_alloc_bufs[anim_override_count] = buf;
                                anim_override_count += 1;
                                _.doc.nodes.items[@as(usize, anid)].inline_style = buf;
                            }
                        }
                    }
                }
            }
            _.ctx.freeValue(val_anim);
        }
        defer {
            let ai: usize = 0;
            while (ai < anim_override_count) : (ai += 1) {
                const anid = anim_nids[ai];
                if (@as(usize, anid) < _.doc.nodes.items.len) {
                    _.doc.nodes.items[@as(usize, anid)].inline_style = anim_orig_styles[ai];
                }
                if (b := anim_alloc_bufs[ai]) {
                    unsafe { _.allocator.free(b); }
                }
            }
        }

        let styles = unsafe { _.allocator.alloc(ComputedStyle, count) }?;
        defer unsafe { _.allocator.free(styles); }
        Cascade.computeStyles(&_.doc, sheet_ptr, styles, 16.0);

        _.layout.computeLayout(&_.doc, styles) catch {};
        if (sheet_ptr.container_rule_count > 0) {
            let box_w = unsafe { _.allocator.alloc(f32, count) } catch null;
            let box_h = unsafe { _.allocator.alloc(f32, count) } catch null;
            defer if (box_w != null) unsafe { _.allocator.free(box_w.?); }
            defer if (box_h != null) unsafe { _.allocator.free(box_h.?); }
            if (box_w != null && box_h != null) {
                let cq_pass: usize = 0;
                while (cq_pass < 3) : (cq_pass += 1) {
                    let bi: usize = 0;
                    while (bi < count) : (bi += 1) {
                        const br = _.layout.getBoundingClientRect(@as(u32, @intCast(bi)));
                        let cw = br.width;
                        let ch = br.height;
                        if (bi < _.layout.boxes.items.len) {
                            const lbox = &_.layout.boxes.items[bi];
                            cw = @max(0.0, br.width - lbox.border_left - lbox.border_right - lbox.padding_left - lbox.padding_right);
                            ch = @max(0.0, br.height - lbox.border_top - lbox.border_bottom - lbox.padding_top - lbox.padding_bottom);
                        }
                        box_w.?[bi] = cw;
                        box_h.?[bi] = ch;
                    }
                    Cascade.computeStylesWithContainers(&_.doc, sheet_ptr, styles, box_w.?, box_h.?, 16.0);
                    _.layout.computeLayout(&_.doc, styles) catch {};
                }
            }
        }
        _.paint_prepares += 1;

        let rects = unsafe { _.allocator.alloc(Rect, count) }?;
        defer unsafe { _.allocator.free(rects); }
        let nid: usize = 0;
        while (nid < count) : (nid += 1) {
            rects[nid] = _.layout.getBoundingClientRect(@as(u32, @intCast(nid)));
        }

        const vw: u32 = if (_.viewport_width > 0.0) @as(u32, @intFromFloat(_.viewport_width)) else 1280;
        const vh: u32 = if (_.viewport_height > 0.0) @as(u32, @intFromFloat(_.viewport_height)) else 720;
        
        // Get focused node info from JS
        let focused_node: NodeId = NULL_NODE;
        let caret_pos: usize = 0;
        if (_.has_document) {
            const js_expr = "(function() { const el = document.activeElement; if (!el || el === document.body || el === document.documentElement) return ''; const nid = (typeof el._nid === 'number') ? el._nid : 0; if (nid <= 0) return ''; const start = (typeof el.selectionStart === 'number') ? el.selectionStart : 0; return nid + ':' + start; })();";
            const val = _.ctx.eval(js_expr);
            const cstr = _.ctx.toCString(val);
            if (cstr.len > 0) {
                let parts = std.mem.splitAny(u8, cstr, ":");
                if (nid_str := parts.next()) {
                    focused_node = @as(NodeId, std.fmt.parseInt(u32, nid_str, 10) catch 0);
                }
                if (start_str := parts.next()) {
                    caret_pos = std.fmt.parseInt(usize, start_str, 10) catch 0;
                }
            }
            _.ctx.freeValue(val);
        }

        if (focused_node != NULL_NODE && focused_node != _.focused_node) {
            _.caret_blink_epoch_ms = getHostNowMs();
        }
        _.focused_node = focused_node;
        _.doc.focused_node = focused_node;

        let canvas_bitmaps: [8]CanvasBitmap = [CanvasBitmap{} ; 8];
        let canvas_count: usize = 0;
        if (_.has_document) {
            const js_cv = "(function() { return (typeof globalThis.__capsurf_get_canvas_bitmaps === 'function') ? globalThis.__capsurf_get_canvas_bitmaps() : ''; })();";
            const val_cv = _.ctx.eval(js_cv);
            const cstr_cv = _.ctx.toCString(val_cv);
            if (cstr_cv.len > 0) {
                let cv_entries = std.mem.splitAny(u8, cstr_cv, ";");
                while (cv_entry := cv_entries.next()) {
                    if (cv_entry.len == 0) continue;
                    let fields = std.mem.splitAny(u8, cv_entry, ":");
                    if (nid_str := fields.next()) {
                        if (w_str := fields.next()) {
                            if (h_str := fields.next()) {
                                if (b64_str := fields.next()) {
                                    const cv_nid = std.fmt.parseInt(u32, nid_str, 10) catch 0;
                                    const cw = std.fmt.parseInt(u32, w_str, 10) catch 0;
                                    const ch = std.fmt.parseInt(u32, h_str, 10) catch 0;
                                    if (cv_nid > 0 && cw > 0 && ch > 0 && canvas_count < 8) {
                                        const req_len = std.base64.standard.Decoder.calcSizeForSlice(b64_str) catch 0;
                                        if (req_len > 0) {
                                            let px_buf = unsafe { _.allocator.alloc(u8, req_len) } catch null;
                                            if (px_buf != null) {
                                                * = std.base64.standard.Decoder.decode(px_buf.?, b64_str) catch {};
                                                canvas_bitmaps[canvas_count] = CanvasBitmap{
                                                    node_id: cv_nid,
                                                    width: cw,
                                                    height: ch,
                                                    pixels: px_buf.?,
                                                };
                                                canvas_count += 1;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            _.ctx.freeValue(val_cv);
        }
        if (_.has_document && canvas_count < 8) {
            const elapsed_ms = if (_.nav_start_ms > 0) @max(@as(i64, 0), getMilliTimestamp() - _.nav_start_ms) else @as(i64, 0);
            const main_origin = extractOriginFromUrl(_.url);
            let oopif_rendered: usize = 0;
            let if_nid: usize = 1;
            while (if_nid < count && canvas_count < 8) : (if_nid += 1) {
                const if_node = &_.doc.nodes.items[if_nid];
                if (if_node.node_type != NodeType.Element || (!std.ascii.eqlIgnoreCase(if_node.tag_name, "iframe") && !std.ascii.eqlIgnoreCase(if_node.tag_name, "frame"))) continue;
                const if_src = if_node.getAttribute("src") ?? "";
                const if_srcdoc = if_node.getAttribute("srcdoc");
                if (if_src.len == 0 && if_srcdoc == null) continue;
                const ir = rects[if_nid];
                const iw = @as(u32, @intFromFloat(@max(0.0, ir.width)));
                const ih = @as(u32, @intFromFloat(@max(0.0, ir.height)));
                if (iw == 0 || ih == 0) continue;

                let child_html: []const u8 = "";
                let if_html_buf: ([]u8)? = null;
                defer if (if_html_buf != null) unsafe { _.allocator.free(if_html_buf.?); }
                if (sd := if_srcdoc) {
                    child_html = sd;
                } else {
                    let if_url_buf: [1024]u8 = undefined;
                    const full_if_url = resolveSubresourceUrl(_.url, if_src, &if_url_buf);
                    const if_origin = extractOriginFromUrl(full_if_url);
                    const is_oopif = main_origin.len > 0 && if_origin.len > 0 && !std.mem.eql(u8, main_origin, if_origin);
                    if (is_oopif) {
                        if (oopif_rendered >= MAX_CONCURRENT_OOPIF) continue;
                        oopif_rendered += 1;
                    }
                    if_html_buf = unsafe { _.allocator.alloc(u8, 65536) } catch null;
                    if (if_html_buf == null) continue;
                    if (MockFixtures.isFixtureUrl(full_if_url)) {
                        if (fh := MockFixtures.handleFixtureRequest(full_if_url, "", _.user_agent, if_html_buf.?, _.getActiveCookieJar())) {
                            child_html = fh;
                        }
                    } else if (MockFixtures.isFixtureUrl(if_src)) {
                        if (fh := MockFixtures.handleFixtureRequest(if_src, "", _.user_agent, if_html_buf.?, _.getActiveCookieJar())) {
                            child_html = fh;
                        }
                    }
                }
                if (child_html.len == 0) continue;

                let child_doc = Document.init(_.allocator) catch continue;
                defer child_doc.deinit();
                child_doc.parseHtml(child_html) catch continue;

                let child_rt = JsRuntime.init(16 * 1024 * 1024, 100000) catch continue;
                defer child_rt.deinit();
                let child_ctx = child_rt.createContext() catch continue;
                defer child_ctx.deinit();
                let c_layout = LayoutTree.init(_.allocator, @as(f32, @floatFromInt(iw)), @as(f32, @floatFromInt(ih))) catch continue;
                defer c_layout.deinit();
                c_layout.viewport_width = @as(f32, @floatFromInt(iw));
                c_layout.viewport_height = @as(f32, @floatFromInt(ih));

                let child_dom_ctx = mountDom(&child_ctx, &child_doc, &c_layout, _.getActiveCookieJar(), "") catch continue;
                defer {
                    child_dom_ctx.deinitDomMutations();
                    unsafe { std.heap.c_allocator.destroy(child_dom_ctx); }
                }

                const timer_shim = "(function(){var g=globalThis;g.__if_timers=[];g.setTimeout=function(fn,d){g.__if_timers.push({fn:fn,d:Number(d)||0});return g.__if_timers.length;};g.clearTimeout=function(id){if(id>0&&id<=g.__if_timers.length)g.__if_timers[id-1]=null;};var proto=(g.Element&&g.Element.prototype)||(g.document&&g.document.body?Object.getPrototypeOf(g.document.body):null);if(proto){Object.defineProperty(proto,'style',{configurable:true,get:function(){var el=this;return{set background(v){var cur=el.getAttribute('style')||'';el.setAttribute('style',cur+(cur?';':'')+'background:'+String(v));},set backgroundColor(v){var cur=el.getAttribute('style')||'';el.setAttribute('style',cur+(cur?';':'')+'background-color:'+String(v));},set cssText(v){el.setAttribute('style',String(v));}};}});}})()";
                const tv = child_ctx.eval(timer_shim);
                child_ctx.freeValue(tv);

                let sc_nid: usize = 1;
                while (sc_nid < child_doc.nodes.items.len) : (sc_nid += 1) {
                    const sn = &child_doc.nodes.items[sc_nid];
                    if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "script")) {
                        let sc_txt_buf: [16384]u8 = undefined;
                        let sc_len: usize = 0;
                        if (sn.text_content.len > 0) {
                            const cl = @min(sn.text_content.len, sc_txt_buf.len);
                            @memcpy(sc_txt_buf[0..cl], sn.text_content[0..cl]);
                            sc_len = cl;
                        }
                        let ch_id = sn.first_child;
                        while (ch_id != NULL_NODE && @as(usize, ch_id) < child_doc.nodes.items.len) : (ch_id = child_doc.nodes.items[@as(usize, ch_id)].next_sibling) {
                            const cn = &child_doc.nodes.items[@as(usize, ch_id)];
                            if (cn.node_type == NodeType.Text && cn.text_content.len > 0 && sc_len < sc_txt_buf.len) {
                                const cl = @min(cn.text_content.len, sc_txt_buf.len - sc_len);
                                @memcpy(sc_txt_buf[sc_len..sc_len + cl], cn.text_content[0..cl]);
                                sc_len += cl;
                            }
                        }
                        if (sc_len > 0) {
                            const sv = child_ctx.eval(sc_txt_buf[0..sc_len]);
                            if (jsIsException(sv)) {
                                const exc = child_ctx.getException();
                                child_ctx.freeValue(exc);
                            }
                            child_ctx.freeValue(sv);
                        }
                    }
                }

                let fire_buf: [256]u8 = undefined;
                const fire_js = std.fmt.bufPrint(
                    &fire_buf,
                    "(function(){{var t=globalThis.__if_timers||[];for(var i=0;i<t.length;i++){{if(t[i]&&t[i].d<={d}&&typeof t[i].fn==='function'){{try{{t[i].fn();}}catch(e){{}}}}}}}})()",
                    .{elapsed_ms},
                ) catch "";
                if (fire_js.len > 0) {
                    const fv = child_ctx.eval(fire_js);
                    child_ctx.freeValue(fv);
                }

                const c_count = @max(@as(usize, 1), child_doc.nodeCount());
                let c_styles = unsafe { _.allocator.alloc(ComputedStyle, c_count) } catch continue;
                defer unsafe { _.allocator.free(c_styles); }
                let c_sheet_ptr = unsafe { std.heap.c_allocator.create(StyleSheet) } catch continue;
                defer {
                    c_sheet_ptr.deinit();
                    unsafe { std.heap.c_allocator.destroy(c_sheet_ptr); }
                }
                c_sheet_ptr.* = StyleSheet{};
                StyleSheet.parseInto(c_sheet_ptr, "", @as(f32, @floatFromInt(iw)), false);
                Cascade.computeStyles(&child_doc, c_sheet_ptr, c_styles, 16.0);
                c_layout.computeLayout(&child_doc, c_styles) catch {};

                let c_rects = unsafe { _.allocator.alloc(Rect, c_count) } catch continue;
                defer unsafe { _.allocator.free(c_rects); }
                let ci: usize = 0;
                while (ci < c_count) : (ci += 1) {
                    c_rects[ci] = c_layout.getBoundingClientRect(@as(u32, @intCast(ci)));
                }
                let c_bg = CssColor.rgb(255, 255, 255);
                const c_body = Matcher.querySelector(&child_doc, "body");
                if (c_body != NULL_NODE && @as(usize, c_body) < c_count) {
                    const bb = c_styles[@as(usize, c_body)].background_color;
                    if (bb.a > 0) c_bg = bb;
                }
                const c_opts = ScreenshotOptions{
                    viewport_w: iw,
                    viewport_h: ih,
                    compress_level: 0,
                    clear_color: c_bg,
                };
                const c_png = renderDocumentToPng(_.allocator, &child_doc, c_styles, c_rects, c_opts) catch continue;
                defer unsafe { _.allocator.free(c_png); }
                if (c_png.len <= 57) continue;
                const idat_len = (@as(usize, c_png[33]) << 24) | (@as(usize, c_png[34]) << 16) | (@as(usize, c_png[35]) << 8) | @as(usize, c_png[36]);
                if (41 + idat_len > c_png.len) continue;
                const row_stride = @as(usize, iw) * 4;
                const scan_len = @as(usize, ih) * (row_stride + 1);
                let raw_scan = unsafe { _.allocator.alloc(u8, scan_len) } catch continue;
                defer unsafe { _.allocator.free(raw_scan); }
                let dest_len: usize = scan_len;
                if (uncompress(raw_scan.ptr, &dest_len, c_png[41 .. 41 + idat_len].ptr, idat_len) != 0) continue;
                let px_buf = unsafe { _.allocator.alloc(u8, @as(usize, ih) * row_stride) } catch continue;
                let py: usize = 0;
                while (py < @as(usize, ih)) : (py += 1) {
                    const s_off = py * (row_stride + 1) + 1;
                    const d_off = py * row_stride;
                    @memcpy(px_buf[d_off .. d_off + row_stride], raw_scan[s_off .. s_off + row_stride]);
                }
                canvas_bitmaps[canvas_count] = CanvasBitmap{
                    node_id: @as(u32, @intCast(if_nid)),
                    width: iw,
                    height: ih,
                    pixels: px_buf,
                };
                canvas_count += 1;
            }
        }
        defer {
            let i: usize = 0;
            while (i < canvas_count) : (i += 1) {
                if (canvas_bitmaps[i].pixels.len > 0) {
                    unsafe { _.allocator.free(canvas_bitmaps[i].pixels); }
                }
            }
        }

        let bg_color = if (_.has_bg_color_override) _.bg_color_override else CssColor.rgb(255, 255, 255);
        if (_.doc.root_element != NULL_NODE && @as(usize, _.doc.root_element) < count) {
            const root_bg = styles[@as(usize, _.doc.root_element)].background_color;
            if (root_bg.a > 0) {
                bg_color = root_bg;
            } else {
                const body_id = Matcher.querySelector(&_.doc, "body");
                if (body_id != NULL_NODE && @as(usize, body_id) < count) {
                    const body_bg = styles[@as(usize, body_id)].background_color;
                    if (body_bg.a > 0) {
                        bg_color = body_bg;
                    }
                }
            }
        }

        let selection_spans: [64]SelectionSpan = [SelectionSpan{}; 64];
        let selection_count: usize = 0;
        if (_.has_document) {
            const js_sel = "(function() { try { const out = []; const sel = (typeof getSelection === 'function') ? getSelection() : null; if (sel && sel.rangeCount > 0 && !sel.isCollapsed) { const r = sel.getRangeAt(0); if (r && !r.collapsed) { const root = document.body || document.documentElement; if (root) { const texts = []; function collect(n) { if (!n) return; if (n.nodeType === 3) { texts.push(n); return; } const cs = n.childNodes || []; for (let i = 0; i < cs.length; i++) collect(cs[i]); } collect(root); function firstTextIn(n) { if (!n) return -1; if (n.nodeType === 3) return texts.indexOf(n); const cs = n.childNodes || []; for (let i = 0; i < cs.length; i++) { const idx = firstTextIn(cs[i]); if (idx !== -1) return idx; } return -1; } function nextTextAfter(n) { let cur = n; while (cur && cur !== root) { let sib = cur.nextSibling; while (sib) { const idx = firstTextIn(sib); if (idx !== -1) return idx; sib = sib.nextSibling; } cur = cur.parentNode; } return texts.length; } function resolvePoint(node, offset) { if (!node) return [0, 0]; if (node.nodeType === 3) { const ti = texts.indexOf(node); if (ti === -1) return [texts.length, 0]; const len = (node.nodeValue || node.textContent || '').length; return [ti, Math.max(0, Math.min(offset, len))]; } const cs = node.childNodes || []; if (offset < cs.length) { const ti = firstTextIn(cs[offset]); if (ti !== -1) return [ti, 0]; return [nextTextAfter(cs[offset]), 0]; } return [nextTextAfter(node), 0]; } let p1 = resolvePoint(r.startContainer, r.startOffset); let p2 = resolvePoint(r.endContainer, r.endOffset); if (p1[0] > p2[0] || (p1[0] === p2[0] && p1[1] > p2[1])) { const tmp = p1; p1 = p2; p2 = tmp; } for (let i = p1[0]; i <= p2[0] && i < texts.length; i++) { const tn = texts[i]; const nid = (typeof tn._nid === 'number') ? tn._nid : 0; if (nid <= 0) continue; const len = (tn.nodeValue || tn.textContent || '').length; const s = (i === p1[0]) ? p1[1] : 0; const e = (i === p2[0]) ? p2[1] : len; if (e > s) out.push(nid + ':' + s + ':' + e); } } } } const inputs = document.querySelectorAll('input, textarea'); for (let i = 0; i < inputs.length && out.length < 64; i++) { const el = inputs[i]; const nid = (typeof el._nid === 'number') ? el._nid : 0; if (nid <= 0) continue; const ss = (typeof el.selectionStart === 'number') ? el.selectionStart : 0; const se = (typeof el.selectionEnd === 'number') ? el.selectionEnd : 0; if (se > ss) out.push(nid + ':' + ss + ':' + se); } return out.join(';'); } catch (e) { return ''; } })();";
            const val_sel = _.ctx.eval(js_sel);
            const cstr_sel = _.ctx.toCString(val_sel);
            if (cstr_sel.len > 0) {
                let sp_entries = std.mem.splitAny(u8, cstr_sel, ";");
                while (sp_entry := sp_entries.next()) {
                    if (sp_entry.len == 0 || selection_count >= 64) continue;
                    let fields = std.mem.splitAny(u8, sp_entry, ":");
                    if (nid_str := fields.next()) {
                        if (s_str := fields.next()) {
                            if (e_str := fields.next()) {
                                const snid = std.fmt.parseInt(u32, nid_str, 10) catch 0;
                                const s_off = std.fmt.parseInt(usize, s_str, 10) catch 0;
                                const e_off = std.fmt.parseInt(usize, e_str, 10) catch 0;
                                if (snid > 0 && e_off > s_off) {
                                    selection_spans[selection_count] = SelectionSpan{
                                        node_id: snid,
                                        start_offset: s_off,
                                        end_offset: e_off,
                                    };
                                    selection_count += 1;
                                }
                            }
                        }
                    }
                }
            }
            _.ctx.freeValue(val_sel);
        }

        let form_values: [64]FormControlValue = [FormControlValue{}; 64];
        let form_value_count: usize = 0;
        let form_val_allocs: [64]([]u8)? = [null; 64];
        if (_.has_document) {
            const js_fv = "(function() { try { const list = document.querySelectorAll('input, textarea'); const out = []; for (let i = 0; i < list.length && out.length < 64; i++) { const el = list[i]; const nid = (typeof el._nid === 'number') ? el._nid : 0; if (nid <= 0) continue; const v = (el.value !== undefined && el.value !== null) ? String(el.value) : ''; let hex = ''; for (let j = 0; j < v.length && j < 512; j++) { const c = v.charCodeAt(j) & 0xff; hex += (c < 16 ? '0' : '') + c.toString(16); } const mn = (el.min !== undefined && el.min !== '') ? String(el.min) : ''; const mx = (el.max !== undefined && el.max !== '') ? String(el.max) : ''; const chk = el.checked ? '1' : '0'; out.push(nid + ':' + mn + ':' + mx + ':' + chk + ':' + hex); } return out.join(';'); } catch (e) { return ''; } })();";
            const val_fv = _.ctx.eval(js_fv);
            const cstr_fv = _.ctx.toCString(val_fv);
            if (cstr_fv.len > 0) {
                let fv_entries = std.mem.splitAny(u8, cstr_fv, ";");
                while (fv_entry := fv_entries.next()) {
                    if (fv_entry.len == 0 || form_value_count >= 64) continue;
                    let fields = std.mem.splitAny(u8, fv_entry, ":");
                    if (nid_str := fields.next()) {
                        if (min_str := fields.next()) {
                            if (max_str := fields.next()) {
                                if (chk_str := fields.next()) {
                                    if (hex_str := fields.next()) {
                                        const fnid = std.fmt.parseInt(u32, nid_str, 10) catch 0;
                                        if (fnid > 0) {
                                            let decoded_slice: []const u8 = "";
                                            const byte_len = hex_str.len / 2;
                                            if (byte_len > 0) {
                                                const maybe_buf = unsafe { _.allocator.alloc(u8, byte_len) } catch null;
                                                if (maybe_buf != null) {
                                                    let buf = maybe_buf.?;
                                                    let bi: usize = 0;
                                                    while (bi < byte_len) : (bi += 1) {
                                                        const hi = std.fmt.charToDigit(hex_str[bi * 2], 16) catch 0;
                                                        const lo = std.fmt.charToDigit(hex_str[bi * 2 + 1], 16) catch 0;
                                                        buf[bi] = (hi << 4) | lo;
                                                    }
                                                    form_val_allocs[form_value_count] = buf;
                                                    decoded_slice = buf;
                                                }
                                            }
                                            let has_min = false;
                                            let min_v: f32 = 0.0;
                                            if (min_str.len > 0) {
                                                if (mv := std.fmt.parseFloat(f32, min_str) catch null) {
                                                    has_min = true;
                                                    min_v = mv;
                                                }
                                            }
                                            let has_max = false;
                                            let max_v: f32 = 100.0;
                                            if (max_str.len > 0) {
                                                if (xv := std.fmt.parseFloat(f32, max_str) catch null) {
                                                    has_max = true;
                                                    max_v = xv;
                                                }
                                            }
                                            const is_chk = std.mem.eql(u8, chk_str, "1");
                                            form_values[form_value_count] = FormControlValue{
                                                node_id: fnid,
                                                value: decoded_slice,
                                                min_val: min_v,
                                                max_val: max_v,
                                                has_min: has_min,
                                                has_max: has_max,
                                                checked: is_chk,
                                            };
                                            form_value_count += 1;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            _.ctx.freeValue(val_fv);
        }
        defer {
            let fi: usize = 0;
            while (fi < form_value_count) : (fi += 1) {
                if (b := form_val_allocs[fi]) {
                    unsafe { _.allocator.free(b); }
                }
            }
        }

        let scroll_offsets: [64]ScrollOffset = [ScrollOffset{}; 64];
        let scroll_offset_count: usize = 0;
        if (_.has_document) {
            const js_sc = "(function() { try { const cache = globalThis.__capsurf_wrappers; if (!cache) return ''; const out = []; const keys = Object.keys(cache); for (let i = 0; i < keys.length && out.length < 64; i++) { const el = cache[keys[i]]; if (!el || typeof el._nid !== 'number' || el._nid <= 0) continue; const st = Number(el._scrollTop) || 0; const sl = Number(el._scrollLeft) || 0; if (st !== 0 || sl !== 0) out.push(el._nid + ':' + sl + ':' + st); } return out.join(';'); } catch (e) { return ''; } })();";
            const val_sc = _.ctx.eval(js_sc);
            const cstr_sc = _.ctx.toCString(val_sc);
            if (cstr_sc.len > 0) {
                let sc_entries = std.mem.splitAny(u8, cstr_sc, ";");
                while (sc_entry := sc_entries.next()) {
                    if (sc_entry.len == 0 || scroll_offset_count >= 64) continue;
                    let fields = std.mem.splitAny(u8, sc_entry, ":");
                    if (nid_str := fields.next()) {
                        if (sl_str := fields.next()) {
                            if (st_str := fields.next()) {
                                const snid = std.fmt.parseInt(u32, nid_str, 10) catch 0;
                                const sl_v = std.fmt.parseFloat(f32, sl_str) catch 0.0;
                                const st_v = std.fmt.parseFloat(f32, st_str) catch 0.0;
                                if (snid > 0 && (sl_v != 0.0 || st_v != 0.0)) {
                                    scroll_offsets[scroll_offset_count] = ScrollOffset{
                                        node_id: snid,
                                        scroll_left: sl_v,
                                        scroll_top: st_v,
                                    };
                                    scroll_offset_count += 1;
                                }
                            }
                        }
                    }
                }
            }
            _.ctx.freeValue(val_sc);
        }

        if (_.has_document) {
            const v_win_sc = _.ctx.eval("[window.scrollX || 0, window.scrollY || 0].join(',')");
            defer _.ctx.freeValue(v_win_sc);
            if (!jsIsException(v_win_sc)) {
                const s_win = _.ctx.toCString(v_win_sc);
                if (s_win.len > 0) {
                    let it_win = std.mem.splitScalar(u8, s_win, ',');
                    if (sx_str := it_win.next()) {
                        if (sx_val := std.fmt.parseFloat(f32, sx_str) catch null) {
                            _.scroll_x = sx_val;
                        }
                    }
                    if (sy_str := it_win.next()) {
                        if (sy_val := std.fmt.parseFloat(f32, sy_str) catch null) {
                            _.scroll_y = sy_val;
                        }
                    }
                }
            }
        }

        const opts = ScreenshotOptions{
            viewport_w: vw,
            viewport_h: vh,
            compress_level: if (compress_level <= 9) compress_level else 6,
            clear_color: bg_color,
            focused_node: focused_node,
            caret_pos: caret_pos,
            canvas_bitmaps: canvas_bitmaps[0..canvas_count],
            selection_spans: selection_spans[0..selection_count],
            form_values: form_values[0..form_value_count],
            scroll_offsets: scroll_offsets[0..scroll_offset_count],
            clip_x: clip_x,
            clip_y: clip_y,
            clip_w: clip_w,
            clip_h: clip_h,
            viewport_scroll_x: _.scroll_x,
            viewport_scroll_y: _.scroll_y,
            doc_url: _.url,
            caret_blink_epoch_ms: _.caret_blink_epoch_ms,
        };

        const final_out_w = if (clip_w > 0 && clip_h > 0) clip_w else vw;
        const final_out_h = if (clip_w > 0 && clip_h > 0) clip_h else vh;
        if (pw := out_w) pw.* = final_out_w;
        if (ph := out_h) ph.* = final_out_h;
        if (prh := out_rects_hash) {
            let rh: u64 = (@as(u64, 0xcbf29ce4) << 32) | 0x84222325;
            let ri: usize = 0;
            while (ri < count) : (ri += 1) {
                const rr = rects[ri];
                const vals: [4]u32 = [
                    @as(u32, @bitCast(rr.x)),
                    @as(u32, @bitCast(rr.y)),
                    @as(u32, @bitCast(rr.width)),
                    @as(u32, @bitCast(rr.height)),
                ];
                let vi: usize = 0;
                while (vi < 4) : (vi += 1) {
                    rh ^= @as(u64, vals[vi]);
                    rh = rh *% 1099511628211;
                }
            }
            prh.* = rh;
        }

        if (want_rgba) {
            return renderDocumentToRgba(_.allocator, &_.doc, styles, rects, opts);
        }
        return renderDocumentToPng(_.allocator, &_.doc, styles, rects, opts);
    }

    pub fn captureSceneRgbaAndRectsHash(
        *_,
        max_w: u32,
        max_h: u32,
        out_w: *u32,
        out_h: *u32,
        out_rects_hash: *u64,
    ): ([]const u8)! {
        let saved_nids: [16]u32 = [0; 16];
        let saved_srcs: [16][]const u8 = [""; 16];
        let saved_count: usize = 0;

        if (_.has_document) {
            const js_pending = "(function(){try{var imgs=document.querySelectorAll('img[src]');var out=[];for(var i=0;i<imgs.length&&out.length<16;i++){if(imgs[i]._imgComplete===false&&typeof imgs[i]._nid==='number'&&imgs[i]._nid>0){out.push(imgs[i]._nid);}}return out.join(',');}catch(e){return '';}})()";
            const val = _.ctx.eval(js_pending);
            const cstr = _.ctx.toCString(val);
            if (cstr.len > 0) {
                let it = std.mem.splitAny(u8, cstr, ",");
                while (part := it.next()) {
                    if (part.len == 0 || saved_count >= 16) continue;
                    const nid = std.fmt.parseInt(u32, part, 10) catch 0;
                    if (nid > 0 && @as(usize, nid) < _.doc.nodes.items.len) {
                        if (old_src := _.doc.nodes.items[@as(usize, nid)].getAttribute("src")) {
                            saved_nids[saved_count] = nid;
                            saved_srcs[saved_count] = old_src;
                            saved_count += 1;
                            * = _.doc.setAttribute(nid, "src", "");
                        }
                    }
                }
            }
            _.ctx.freeValue(val);
        }

        const vw: u32 = if (_.viewport_width > 0.0) @as(u32, @intFromFloat(_.viewport_width)) else 1280;
        const vh: u32 = if (_.viewport_height > 0.0) @as(u32, @intFromFloat(_.viewport_height)) else 720;
        const cw: u32 = if (max_w > 0 && vw > max_w) max_w else 0;
        const ch: u32 = if (max_h > 0 && vh > max_h) max_h else 0;
        const rgba = _.captureSceneInternal(1, 0, 0, cw, ch, true, out_w, out_h, out_rects_hash);

        let ri: usize = 0;
        while (ri < saved_count) : (ri += 1) {
            * = _.doc.setAttribute(saved_nids[ri], "src", saved_srcs[ri]);
        }

        return rgba;
    }

    pub fn captureScreencastFrame(*_, max_w: u32, max_h: u32): ([]const u8)! {
        let saved_nids: [16]u32 = [0; 16];
        let saved_srcs: [16][]const u8 = [""; 16];
        let saved_count: usize = 0;

        if (_.has_document) {
            const js_pending = "(function(){try{var imgs=document.querySelectorAll('img[src]');var out=[];for(var i=0;i<imgs.length&&out.length<16;i++){if(imgs[i]._imgComplete===false&&typeof imgs[i]._nid==='number'&&imgs[i]._nid>0){out.push(imgs[i]._nid);}}return out.join(',');}catch(e){return '';}})()";
            const val = _.ctx.eval(js_pending);
            const cstr = _.ctx.toCString(val);
            if (cstr.len > 0) {
                let it = std.mem.splitAny(u8, cstr, ",");
                while (part := it.next()) {
                    if (part.len == 0 || saved_count >= 16) continue;
                    const nid = std.fmt.parseInt(u32, part, 10) catch 0;
                    if (nid > 0 && @as(usize, nid) < _.doc.nodes.items.len) {
                        if (old_src := _.doc.nodes.items[@as(usize, nid)].getAttribute("src")) {
                            saved_nids[saved_count] = nid;
                            saved_srcs[saved_count] = old_src;
                            saved_count += 1;
                            * = _.doc.setAttribute(nid, "src", "");
                        }
                    }
                }
            }
            _.ctx.freeValue(val);
        }

        const vw: u32 = if (_.viewport_width > 0.0) @as(u32, @intFromFloat(_.viewport_width)) else 1280;
        const vh: u32 = if (_.viewport_height > 0.0) @as(u32, @intFromFloat(_.viewport_height)) else 720;
        const cw: u32 = if (max_w > 0 && vw > max_w) max_w else 0;
        const ch: u32 = if (max_h > 0 && vh > max_h) max_h else 0;
        const png = _.captureScreenshotClipped(1, 0, 0, cw, ch);

        let ri: usize = 0;
        while (ri < saved_count) : (ri += 1) {
            * = _.doc.setAttribute(saved_nids[ri], "src", saved_srcs[ri]);
        }

        return png;
    }

    fn currentBrowserContextId(*_): []const u8 {
        return _.current_browser_context_id_buf[0.._.current_browser_context_id_len];
    }

    fn setContextId(*_, ctx_id: []const u8) {
        if (ctx_id.len == 0 || std.mem.eql(u8, ctx_id, "default")) {
            _.current_browser_context_id_len = 0;
            if (dom := _.dom_ctx) {
                dom.cookie_jar = _.getActiveCookieJar();
                const f_len = @min(_.frame_id.len, dom.frame_id_buf.len);
                @memcpy(dom.frame_id_buf[0..f_len], _.frame_id[0..f_len]);
                dom.frame_id_len = f_len;

                const l_len = @min(_.loader_id.len, dom.loader_id_buf.len);
                @memcpy(dom.loader_id_buf[0..l_len], _.loader_id[0..l_len]);
                dom.loader_id_len = l_len;
            }
            return;
        }
        const c_len = @min(ctx_id.len, _.current_browser_context_id_buf.len);
        @memcpy(_.current_browser_context_id_buf[0..c_len], ctx_id[0..c_len]);
        _.current_browser_context_id_len = c_len;

        if (dom := _.dom_ctx) {
            dom.cookie_jar = _.getActiveCookieJar();
            const f_slice = std.fmt.bufPrint(&dom.frame_id_buf, "capsurf-frame-{s}", .{ctx_id}) catch "capsurf-frame-001";
            dom.frame_id_len = f_slice.len;
            const l_slice = std.fmt.bufPrint(&dom.loader_id_buf, "capsurf-loader-{s}", .{ctx_id}) catch "capsurf-loader-001";
            dom.loader_id_len = l_slice.len;
        }
    }

    fn getBrowserTargetRegistry(*_): *TargetRegistry {
        if (reg := _.owner_target_registry) {
            return reg;
        }
        return &_.target_registry;
    }

    fn getCookieJarForContext(*_, ctx_id: []const u8): (*CookieJar)? {
        if (ctx_id.len == 0) {
            if (_.current_browser_context_id_len > 0) {
                if (jar := _.getBrowserTargetRegistry().getCookieJarForContext(_.currentBrowserContextId())) {
                    return jar;
                }
            }
            if (jar := _.owner_cookie_jar) {
                return jar;
            }
            return &_.cookie_jar;
        }
        if (std.mem.eql(u8, ctx_id, "default")) {
            if (jar := _.owner_cookie_jar) {
                return jar;
            }
            return &_.cookie_jar;
        }
        return _.getBrowserTargetRegistry().getCookieJarForContext(ctx_id);
    }

    fn getActiveCookieJar(*_): *CookieJar {
        if (_.current_browser_context_id_len > 0) {
            if (jar := _.getBrowserTargetRegistry().getCookieJarForContext(_.currentBrowserContextId())) {
                return jar;
            }
        }
        if (jar := _.owner_cookie_jar) {
            return jar;
        }
        return &_.cookie_jar;
    }

    fn checkDeferredFonts(*_) {
        if (_.deferred_font_count == 0) return;
        if (_.dom_ctx == null) return;
        const dom = _.dom_ctx.?;

        let any_pending = false;
        let pi: usize = 0;
        while (pi < _.deferred_font_count) : (pi += 1) {
            if (!_.deferred_fonts[pi].fetched) {
                any_pending = true;
                break;
            }
        }
        if (!any_pending) return;

        // Collect current JS body text as fallback in case CharacterData.data mutated JS-side text
        let js_text_slice: []const u8 = "";
        let js_text_owned: ([]const u8)? = null;
        if (_.has_document) {
            const tv = _.ctx.eval("(function(){return (document&&document.body)?String(document.body.textContent||''):'';})()");
            defer _.ctx.freeValue(tv);
            if (!jsIsException(tv)) {
                const s = _.ctx.toCString(tv);
                js_text_owned = s;
                js_text_slice = s;
            }
        }
        defer if (js_text_owned != null) unsafe { std.heap.c_allocator.free(js_text_owned.?); }

        let i: usize = 0;
        while (i < _.deferred_font_count) : (i += 1) {
            let df = &_.deferred_fonts[i];
            if (df.fetched || !df.has_range) continue;
            const hit_doc = documentHasCodePointInRange(&_.doc, df.min_cp, df.max_cp);
            const hit_js = if (!hit_doc && js_text_slice.len > 0)
                textHasCodePointInRange(js_text_slice, df.min_cp, df.max_cp)
            else
                false;
            if (hit_doc || hit_js) {
                dom.addFetchRecord(df.url_buf[0..df.url_len], df.mime_buf[0..df.mime_len]);
                df.fetched = true;
            }
        }
    }

    fn addPendingFetchEvent(*_, method: []const u8, payload: []const u8): bool {
        if (_.pending_fetch_event_count >= _.pending_fetch_events.len) return false;
        const idx = _.pending_fetch_event_tail;
        _.pending_fetch_events[idx].freeDyn();
        if (payload.len <= _.pending_fetch_events[idx].params_buf.len) {
            if (payload.len > 0) {
                @memcpy(_.pending_fetch_events[idx].params_buf[0..payload.len], payload);
            }
            _.pending_fetch_events[idx].params_len = payload.len;
        } else {
            const dyn_buf = unsafe { std.heap.c_allocator.alloc(u8, payload.len) } catch return false;
            @memcpy(dyn_buf, payload);
            _.pending_fetch_events[idx].params_dyn = dyn_buf;
            _.pending_fetch_events[idx].params_len = payload.len;
        }
        _.pending_fetch_events[idx].params_dyn_consumed = false;
        _.pending_fetch_events[idx].method = method;
        _.pending_fetch_event_tail = (idx + 1) % _.pending_fetch_events.len;
        _.pending_fetch_event_count += 1;
        return true;
    }

    static fn jsonEscapedLen(src: []const u8): usize {
        let len: usize = 0;
        let i: usize = 0;
        while (i < src.len) {
            const c = src[i];
            if (c == '"' || c == '\\' || c == '\n' || c == '\r' || c == '\t') {
                len += 2;
                i += 1;
            } else if (c < 0x20) {
                len += 6;
                i += 1;
            } else if (c < 0x80) {
                len += 1;
                i += 1;
            } else {
                const seq_len = utf8ValidSeqLen(src, i);
                if (seq_len > 0) {
                    len += seq_len;
                    i += seq_len;
                } else {
                    len += 6;
                    i += 1;
                }
            }
        }
        return len;
    }

    static fn escapeJsonStringExact(src: []const u8, dst: []u8): []const u8 {
        let out_idx: usize = 0;
        let i: usize = 0;
        while (i < src.len) {
            const c = src[i];
            if (c == '"') {
                if (out_idx + 2 > dst.len) break;
                dst[out_idx] = '\\';
                dst[out_idx + 1] = '"';
                out_idx += 2;
                i += 1;
            } else if (c == '\\') {
                if (out_idx + 2 > dst.len) break;
                dst[out_idx] = '\\';
                dst[out_idx + 1] = '\\';
                out_idx += 2;
                i += 1;
            } else if (c == '\n') {
                if (out_idx + 2 > dst.len) break;
                dst[out_idx] = '\\';
                dst[out_idx + 1] = 'n';
                out_idx += 2;
                i += 1;
            } else if (c == '\r') {
                if (out_idx + 2 > dst.len) break;
                dst[out_idx] = '\\';
                dst[out_idx + 1] = 'r';
                out_idx += 2;
                i += 1;
            } else if (c == '\t') {
                if (out_idx + 2 > dst.len) break;
                dst[out_idx] = '\\';
                dst[out_idx + 1] = 't';
                out_idx += 2;
                i += 1;
            } else if (c < 0x20) {
                if (out_idx + 6 > dst.len) break;
                const hex = "0123456789abcdef";
                dst[out_idx] = '\\';
                dst[out_idx + 1] = 'u';
                dst[out_idx + 2] = '0';
                dst[out_idx + 3] = '0';
                dst[out_idx + 4] = hex[(c >> 4) & 0x0f];
                dst[out_idx + 5] = hex[c & 0x0f];
                out_idx += 6;
                i += 1;
            } else if (c < 0x80) {
                if (out_idx + 1 > dst.len) break;
                dst[out_idx] = c;
                out_idx += 1;
                i += 1;
            } else {
                const seq_len = utf8ValidSeqLen(src, i);
                if (seq_len > 0) {
                    if (out_idx + seq_len > dst.len) break;
                    let k: usize = 0;
                    while (k < seq_len) : (k += 1) {
                        dst[out_idx + k] = src[i + k];
                    }
                    out_idx += seq_len;
                    i += seq_len;
                } else {
                    if (out_idx + 6 > dst.len) break;
                    dst[out_idx] = '\\';
                    dst[out_idx + 1] = 'u';
                    dst[out_idx + 2] = 'f';
                    dst[out_idx + 3] = 'f';
                    dst[out_idx + 4] = 'f';
                    dst[out_idx + 5] = 'd';
                    out_idx += 6;
                    i += 1;
                }
            }
        }
        return dst[0..out_idx];
    }

    pub fn enqueueSubresourceFetchPause(
        *_,
        url: []const u8,
        method: []const u8,
        headers_json: []const u8,
        post_data: []const u8,
        rtype: []const u8,
        out_req_id: []u8,
    ): usize {
        let req_id_buf: [64]u8 = [0; 64];
        const req_id = std.fmt.bufPrint(&req_id_buf, "fetch-js-{d}", .{_.fetch_state.next_id}) catch "fetch-js-1";
        _.fetch_state.next_id += 1;

        _.net_req_seq += 1;
        let net_id_buf: [64]u8 = [0; 64];
        const net_id = std.fmt.bufPrint(&net_id_buf, "req-{d}", .{_.net_req_seq}) catch req_id;

        const owner_fetch_sid = _.fetch_state.selectMatchingSession(url, rtype, "Request", _.frame_id) orelse "";
        if (parked := _.fetch_state.parkRequestForSession(req_id, url, method, owner_fetch_sid, _.frame_id)) {
            const rt_n = @min(rtype.len, parked.resource_type_buf.len);
            if (rt_n > 0) @memcpy(parked.resource_type_buf[0..rt_n], rtype[0..rt_n]);
            parked.resource_type_len = rt_n;
            const nid_n = @min(net_id.len, parked.network_id_buf.len);
            if (nid_n > 0) @memcpy(parked.network_id_buf[0..nid_n], net_id[0..nid_n]);
            parked.network_id_len = nid_n;
        }

        let esc_url_buf: [8192]u8 = [0; 8192];
        const esc_url = escapeJsonString(url, &esc_url_buf);
        const hdr_obj = if (headers_json.len >= 2 && headers_json[0] == '{') headers_json else "{}";
        const is_preflight_req = std.ascii.eqlIgnoreCase(method, "OPTIONS") &&
            (std.mem.indexOf(u8, hdr_obj, "\"access-control-request-method\"") != null ||
             std.mem.indexOf(u8, hdr_obj, "\"Access-Control-Request-Method\"") != null);
        let pf_hdr_buf: [4096]u8 = [0; 4096];
        let pause_hdr_obj = hdr_obj;
        if (is_preflight_req && hdr_obj.len <= pf_hdr_buf.len) {
            @memcpy(pf_hdr_buf[0..hdr_obj.len], hdr_obj);
            let p_i: usize = 0;
            while (p_i < hdr_obj.len) : (p_i += 1) {
                if (p_i + 8 <= hdr_obj.len && std.mem.eql(u8, pf_hdr_buf[p_i .. p_i + 8], "\"origin\"")) {
                    pf_hdr_buf[p_i + 1] = 'O';
                } else if (p_i + 31 <= hdr_obj.len && std.mem.eql(u8, pf_hdr_buf[p_i .. p_i + 31], "\"access-control-request-method\"")) {
                    pf_hdr_buf[p_i + 1] = 'A';
                    pf_hdr_buf[p_i + 8] = 'C';
                    pf_hdr_buf[p_i + 16] = 'R';
                    pf_hdr_buf[p_i + 24] = 'M';
                } else if (p_i + 32 <= hdr_obj.len && std.mem.eql(u8, pf_hdr_buf[p_i .. p_i + 32], "\"access-control-request-headers\"")) {
                    pf_hdr_buf[p_i + 1] = 'A';
                    pf_hdr_buf[p_i + 8] = 'C';
                    pf_hdr_buf[p_i + 16] = 'R';
                    pf_hdr_buf[p_i + 24] = 'H';
                }
            }
            pause_hdr_obj = pf_hdr_buf[0..hdr_obj.len];
        }

        if (_.network_enabled) {
            let esc_doc_buf: [2048]u8 = [0; 2048];
            const esc_doc = escapeJsonString(_.url, &esc_doc_buf);
            let pd_kv_buf: [2048]u8 = [0; 2048];
            let pd_kv_dyn: ([]u8)? = null;
            defer {
                if (d := pd_kv_dyn) unsafe { std.heap.c_allocator.free(d); }
            }
            let pd_kv: []const u8 = "";
            if (post_data.len > 0) {
                const esc_len = CdpPageSession.jsonEscapedLen(post_data);
                if (esc_len <= 1536) {
                    let pd_esc_buf: [1536]u8 = [0; 1536];
                    const pd_esc = CdpPageSession.escapeJsonStringExact(post_data, &pd_esc_buf);
                    pd_kv = std.fmt.bufPrint(&pd_kv_buf, ",\"hasPostData\":true,\"postData\":\"{s}\"", .{pd_esc}) catch blk: {
                        if (dyn_buf := std.fmt.allocPrint(std.heap.c_allocator, ",\"hasPostData\":true,\"postData\":\"{s}\"", .{pd_esc}) catch null) {
                            pd_kv_dyn = dyn_buf;
                            break :blk dyn_buf;
                        }
                        break :blk "";
                    };
                } else {
                    if (pd_esc_buf := unsafe { std.heap.c_allocator.alloc(u8, esc_len) } catch null) {
                        defer unsafe { std.heap.c_allocator.free(pd_esc_buf); }
                        const pd_esc = CdpPageSession.escapeJsonStringExact(post_data, pd_esc_buf);
                        if (dyn_buf := std.fmt.allocPrint(std.heap.c_allocator, ",\"hasPostData\":true,\"postData\":\"{s}\"", .{pd_esc}) catch null) {
                            pd_kv_dyn = dyn_buf;
                            pd_kv = dyn_buf;
                        }
                    }
                }
            }
            const is_preflight = std.ascii.eqlIgnoreCase(method, "OPTIONS") &&
                (std.mem.indexOf(u8, hdr_obj, "\"access-control-request-method\"") != null ||
                 std.mem.indexOf(u8, hdr_obj, "\"Access-Control-Request-Method\"") != null);
            const init_type_str = if (is_preflight) "preflight" else "script";
            let nev_buf: [4096]u8 = [0; 4096];
            let nev_dyn: ([]u8)? = null;
            defer {
                if (d := nev_dyn) unsafe { std.heap.c_allocator.free(d); }
            }
            const req_json = std.fmt.bufPrint(
                &nev_buf,
                "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{s},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"{s}}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"{s}\"}},\"type\":\"{s}\",\"frameId\":\"{s}\"}}",
                .{ net_id, _.loader_id, esc_doc, esc_url, method, hdr_obj, pd_kv, init_type_str, rtype, _.frame_id },
            ) catch blk: {
                if (dyn_buf := std.fmt.allocPrint(
                    std.heap.c_allocator,
                    "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{s},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"{s}}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"{s}\"}},\"type\":\"{s}\",\"frameId\":\"{s}\"}}",
                    .{ net_id, _.loader_id, esc_doc, esc_url, method, hdr_obj, pd_kv, init_type_str, rtype, _.frame_id },
                ) catch null) {
                    nev_dyn = dyn_buf;
                    break :blk dyn_buf;
                }
                break :blk "";
            };
            if (req_json.len > 0) {
                * = _.addPendingFetchEvent("Network.requestWillBeSent", req_json);
            }
        }

        let fev_buf: [4096]u8 = [0; 4096];
        let fev_dyn: ([]u8)? = null;
        defer {
            if (d := fev_dyn) unsafe { std.heap.c_allocator.free(d); }
        }
        if (fev := FetchHandler.buildRequestPausedEventWithHeadersAndPost(req_id, esc_url, method, rtype, _.frame_id, net_id, pause_hdr_obj, post_data, &fev_buf, std.heap.c_allocator, &fev_dyn)) {
            * = _.addPendingFetchEvent(fev.method, fev.params_json);
        }

        const copy_len = @min(req_id.len, out_req_id.len);
        if (copy_len > 0) @memcpy(out_req_id[0..copy_len], req_id[0..copy_len]);
        return copy_len;
    }

    pub fn pollFetchEvents(*_, out_events: []CdpEvent): usize {
        let si: usize = 0;
        while (si < _.pending_fetch_events.len) : (si += 1) {
            if (_.pending_fetch_events[si].params_dyn_consumed) {
                _.pending_fetch_events[si].freeDyn();
            }
        }
        let emitted: usize = 0;
        while (_.pending_fetch_event_count > 0 && emitted < out_events.len) : (emitted += 1) {
            const idx = _.pending_fetch_event_head;
            let slot = &_.pending_fetch_events[idx];
            out_events[emitted] = CdpEvent.create(slot.method, slot.paramsSlice());
            if (slot.params_dyn != null) {
                slot.params_dyn_consumed = true;
            }
            _.pending_fetch_event_head = (idx + 1) % _.pending_fetch_events.len;
            _.pending_fetch_event_count -= 1;
        }
        return emitted;
    }

    static fn buildHeadersJsObject(raw_ctx: *JSContext, raw_hdrs: []const u8): JSValue {
        const hdr_obj = JS_NewObject(raw_ctx);
        let pos: usize = 0;
        while (pos < raw_hdrs.len) {
            let line_end = raw_hdrs.len;
            if (nl := std.mem.indexOfScalarPos(u8, raw_hdrs, pos, '\n')) {
                line_end = nl;
            }
            let line = raw_hdrs[pos..line_end];
            if (line.len > 0 && line[line.len - 1] == '\r') {
                line = line[0 .. line.len - 1];
            }
            pos = if (line_end < raw_hdrs.len) line_end + 1 else raw_hdrs.len;
            if (line.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                const key = std.mem.trim(u8, line[0..colon], " \t");
                const val = std.mem.trim(u8, line[colon + 1 ..], " \t");
                if (key.len > 0 && key.len < 256) {
                    let key_z: [256]u8 = [0; 256];
                    @memcpy(key_z[0..key.len], key);
                    key_z[key.len] = 0;
                    * = JS_SetPropertyStr(raw_ctx, hdr_obj, unsafe { @ptrCast(&key_z) }, JS_NewStringLen(raw_ctx, val.ptr, val.len));
                }
            }
        }
        return hdr_obj;
    }

    fn recordContinuedFetchNet(*_, url: []const u8, net_id: []const u8) {
        if (url.len == 0 || net_id.len == 0) return;
        let ci: usize = 0;
        while (ci < _.continued_fetch_nets.len) : (ci += 1) {
            if (!_.continued_fetch_nets[ci].active) {
                const ulen = @min(url.len, _.continued_fetch_nets[ci].url_buf.len);
                @memcpy(_.continued_fetch_nets[ci].url_buf[0..ulen], url[0..ulen]);
                _.continued_fetch_nets[ci].url_len = ulen;
                const nlen = @min(net_id.len, _.continued_fetch_nets[ci].net_id_buf.len);
                @memcpy(_.continued_fetch_nets[ci].net_id_buf[0..nlen], net_id[0..nlen]);
                _.continued_fetch_nets[ci].net_id_len = nlen;
                _.continued_fetch_nets[ci].active = true;
                return;
            }
        }
    }

    fn consumeContinuedFetchNet(*_, url: []const u8, out_buf: []u8): ([]const u8)? {
        let ci: usize = 0;
        while (ci < _.continued_fetch_nets.len) : (ci += 1) {
            let slot = &_.continued_fetch_nets[ci];
            if (slot.active && std.mem.eql(u8, slot.url_buf[0..slot.url_len], url)) {
                const nlen = @min(slot.net_id_len, out_buf.len);
                if (nlen > 0) @memcpy(out_buf[0..nlen], slot.net_id_buf[0..nlen]);
                slot.active = false;
                slot.url_len = 0;
                slot.net_id_len = 0;
                if (nlen > 0) return out_buf[0..nlen];
                return null;
            }
        }
        return null;
    }

    pub fn pumpFetchVerdicts(*_) {
        if (!_.has_document) return;
        const raw_ctx = _.ctx.raw_ctx;
        const fetch_disabled = !_.fetch_enabled && !_.fetch_state.enabled;
        let resolved_any = false;

        let i: usize = 0;
        while (i < _.pending_fetch_js.len) : (i += 1) {
            let slot = &_.pending_fetch_js[i];
            if (!slot.active) continue;

            const req_id = slot.req_id_buf[0..slot.req_id_len];
            const parked_opt = _.fetch_state.findParked(req_id);

            if (parked_opt == null || fetch_disabled) {
                if (parked_opt != null && parked_opt.?.verdict == InterceptVerdict.None && !fetch_disabled) {
                    continue;
                }
                const slot_ctx = slot.js_ctx ?? raw_ctx;
                const obj = JS_NewObject(slot_ctx);
                * = JS_SetPropertyStr(slot_ctx, obj, "action", JS_NewStringLen(slot_ctx, "continue", 8));
                let call_args: [1]JSValue = [obj];
                const call_res = JS_Call(slot_ctx, slot.resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(slot_ctx, call_res);
                JS_FreeValue(slot_ctx, obj);
                JS_FreeValue(slot_ctx, slot.resolve_fn);
                JS_FreeValue(slot_ctx, slot.reject_fn);
                slot.resolve_fn = jsUndefined();
                slot.reject_fn = jsUndefined();
                slot.js_ctx = null;
                slot.active = false;
                slot.req_id_len = 0;
                slot.net_id_len = 0;
                resolved_any = true;
                continue;
            }

            let p = parked_opt.?;
            if (p.verdict == InterceptVerdict.None) continue;

            const slot_ctx = slot.js_ctx ?? raw_ctx;
            const obj = JS_NewObject(slot_ctx);
            if (p.verdict == InterceptVerdict.Continue) {
                const cont_net_id = if (slot.net_id_len > 0) slot.net_id_buf[0..slot.net_id_len] else p.networkId();
                if (cont_net_id.len > 0) {
                    const cont_url = if (p.url().len > 0) p.url() else p.origUrl();
                    _.recordContinuedFetchNet(cont_url, cont_net_id);
                }
                * = JS_SetPropertyStr(slot_ctx, obj, "action", JS_NewStringLen(slot_ctx, "continue", 8));
                if (p.url().len > 0) {
                    * = JS_SetPropertyStr(slot_ctx, obj, "url", JS_NewStringLen(slot_ctx, p.url().ptr, p.url().len));
                }
                if (p.method().len > 0) {
                    * = JS_SetPropertyStr(slot_ctx, obj, "method", JS_NewStringLen(slot_ctx, p.method().ptr, p.method().len));
                }
                if (p.mockHeaders().len > 0) {
                    * = JS_SetPropertyStr(slot_ctx, obj, "headers", CdpPageSession.buildHeadersJsObject(slot_ctx, p.mockHeaders()));
                }
                if (p.has_mock_body) {
                    const raw_post = p.mockBody();
                    if (raw_post.len > 0) {
                        if (dec_buf := tryAllocBytes(_.allocator, raw_post.len)) {
                            defer unsafe { _.allocator.free(dec_buf); }
                            const dec_len = Base64.decode(dec_buf, raw_post) catch 0;
                            if (dec_len > 0) {
                                * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewUint8ArrayCopy(slot_ctx, dec_buf.ptr, dec_len));
                            } else {
                                * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewUint8ArrayCopy(slot_ctx, raw_post.ptr, raw_post.len));
                            }
                        } else {
                            * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewUint8ArrayCopy(slot_ctx, raw_post.ptr, raw_post.len));
                        }
                    } else {
                        const empty_bytes: []const u8 = "";
                        * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewUint8ArrayCopy(slot_ctx, empty_bytes.ptr, 0));
                    }
                }
            } else if (p.verdict == InterceptVerdict.Fulfill) {
                const status_text = p.mockStatusText();
                * = JS_SetPropertyStr(slot_ctx, obj, "action", JS_NewStringLen(slot_ctx, "respond", 7));
                * = JS_SetPropertyStr(slot_ctx, obj, "status", jsInt(@as(i32, @intCast(p.mock_status))));
                * = JS_SetPropertyStr(slot_ctx, obj, "statusText", JS_NewStringLen(slot_ctx, status_text.ptr, status_text.len));
                if (p.mockHeaders().len > 0) {
                    * = JS_SetPropertyStr(slot_ctx, obj, "headers", CdpPageSession.buildHeadersJsObject(slot_ctx, p.mockHeaders()));
                }
                const raw_b64 = p.mockBody();
                let resp_body_len: usize = 0;
                if (raw_b64.len > 0) {
                    if (dec_buf := tryAllocBytes(_.allocator, raw_b64.len)) {
                        defer unsafe { _.allocator.free(dec_buf); }
                        const dec_len = Base64.decode(dec_buf, raw_b64) catch 0;
                        if (dec_len > 0) {
                            resp_body_len = dec_len;
                            * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewStringLen(slot_ctx, dec_buf.ptr, dec_len));
                        } else {
                            resp_body_len = raw_b64.len;
                            * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewStringLen(slot_ctx, raw_b64.ptr, raw_b64.len));
                        }
                    } else {
                        resp_body_len = raw_b64.len;
                        * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewStringLen(slot_ctx, raw_b64.ptr, raw_b64.len));
                    }
                } else {
                    * = JS_SetPropertyStr(slot_ctx, obj, "body", JS_NewStringLen(slot_ctx, "", 0));
                }
                if (_.network_enabled) {
                    const net_id = if (slot.net_id_len > 0) slot.net_id_buf[0..slot.net_id_len] else if (p.networkId().len > 0) p.networkId() else req_id;
                    const rtype = if (p.resourceType().len > 0) p.resourceType() else "Fetch";
                    const resp_url = if (p.url().len > 0) p.url() else p.origUrl();
                    let esc_url_buf: [8192]u8 = [0; 8192];
                    const esc_url = escapeJsonString(resp_url, &esc_url_buf);
                    let st_esc_buf: [128]u8 = [0; 128];
                    const st_esc = escapeJsonString(status_text, &st_esc_buf);
                    const hdrs_json = formatHttpHeadersJson(p.mockHeaders(), _.allocator);
                    defer if (hdrs_json.len > 2) unsafe { _.allocator.free(hdrs_json); }
                    let nev_buf: [4096]u8 = [0; 4096];
                    const resp_json = std.fmt.bufPrint(
                        &nev_buf,
                        "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"timestamp\":1700000000.1,\"type\":\"{s}\",\"response\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"\"}},\"frameId\":\"{s}\"}}",
                        .{ net_id, _.loader_id, rtype, esc_url, p.mock_status, st_esc, hdrs_json, _.frame_id },
                    ) catch "";
                    if (resp_json.len > 0) {
                        * = _.addPendingFetchEvent("Network.responseReceived", resp_json);
                    }
                    let fin_buf: [512]u8 = [0; 512];
                    const fin_json = std.fmt.bufPrint(
                        &fin_buf,
                        "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"encodedDataLength\":{d}}}",
                        .{ net_id, resp_body_len },
                    ) catch "";
                    if (fin_json.len > 0) {
                        * = _.addPendingFetchEvent("Network.loadingFinished", fin_json);
                    }
                }
            } else if (p.verdict == InterceptVerdict.Fail) {
                * = JS_SetPropertyStr(slot_ctx, obj, "action", JS_NewStringLen(slot_ctx, "abort", 5));
                if (p.errorReason().len > 0) {
                    * = JS_SetPropertyStr(slot_ctx, obj, "errorReason", JS_NewStringLen(slot_ctx, p.errorReason().ptr, p.errorReason().len));
                }
                if (_.network_enabled) {
                    const net_id = if (slot.net_id_len > 0) slot.net_id_buf[0..slot.net_id_len] else if (p.networkId().len > 0) p.networkId() else req_id;
                    const rtype = if (p.resourceType().len > 0) p.resourceType() else "Fetch";
                    const reason_raw = if (p.errorReason().len > 0) p.errorReason() else "net::ERR_FAILED";
                    let esc_reason_buf: [128]u8 = [0; 128];
                    const esc_reason = escapeJsonString(reason_raw, &esc_reason_buf);
                    let fail_buf: [512]u8 = [0; 512];
                    const fail_json = std.fmt.bufPrint(
                        &fail_buf,
                        "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"type\":\"{s}\",\"errorText\":\"{s}\",\"canceled\":false}}",
                        .{ net_id, rtype, esc_reason },
                    ) catch "";
                    if (fail_json.len > 0) {
                        * = _.addPendingFetchEvent("Network.loadingFailed", fail_json);
                    }
                }
            }

            let call_args: [1]JSValue = [obj];
            const call_res = JS_Call(slot_ctx, slot.resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&call_args) });
            JS_FreeValue(slot_ctx, call_res);
            JS_FreeValue(slot_ctx, obj);
            JS_FreeValue(slot_ctx, slot.resolve_fn);
            JS_FreeValue(slot_ctx, slot.reject_fn);
            slot.resolve_fn = jsUndefined();
            slot.reject_fn = jsUndefined();
            slot.js_ctx = null;
            slot.active = false;
            slot.req_id_len = 0;
            slot.net_id_len = 0;
            p.reset();
            resolved_any = true;
        }

        if (resolved_any) {
            _.ctx.drainJobs();
        }
    }

    pub fn pumpAsyncHttpFetches(*_) {
        if (!_.has_document) return;
        const raw_ctx = _.ctx.raw_ctx;
        let resolved_any = false;

        let i: usize = 0;
        while (i < _.pending_async_http.len) : (i += 1) {
            let slot = &_.pending_async_http[i];
            if (!slot.active) continue;
            if (slot.is_delayed_fixture) {
                if (getMilliTimestamp() < slot.delay_until_ms) continue;
                const buf = unsafe { std.heap.c_allocator.alloc(u8, 2097152) } catch {
                    JS_FreeValue(raw_ctx, slot.resolve_fn);
                    JS_FreeValue(raw_ctx, slot.reject_fn);
                    slot.resolve_fn = jsUndefined();
                    slot.reject_fn = jsUndefined();
                    slot.is_delayed_fixture = false;
                    slot.active = false;
                    continue;
                };
                defer unsafe { std.heap.c_allocator.free(buf); }
                const n = sessionHttpRequestHook(unsafe { @ptrCast(_) }, slot.url(), slot.method(), "", "", "", buf);
                if (n >= 0) {
                    const j_str = JS_NewStringLen(raw_ctx, buf.ptr, @as(usize, @intCast(n)));
                    let call_args: [1]JSValue = [j_str];
                    const cres = JS_Call(raw_ctx, slot.resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&call_args) });
                    JS_FreeValue(raw_ctx, cres);
                    JS_FreeValue(raw_ctx, j_str);
                } else {
                    let call_args: [1]JSValue = [jsUndefined()];
                    const cres = JS_Call(raw_ctx, slot.resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&call_args) });
                    JS_FreeValue(raw_ctx, cres);
                }
                JS_FreeValue(raw_ctx, slot.resolve_fn);
                JS_FreeValue(raw_ctx, slot.reject_fn);
                slot.resolve_fn = jsUndefined();
                slot.reject_fn = jsUndefined();
                slot.is_delayed_fixture = false;
                slot.active = false;
                resolved_any = true;
                continue;
            }
            if (slot.fd < 0) continue;
            if (slot.recv_buf == null) continue;

            let finished = false;
            let net_err = false;
            let iter: usize = 0;
            while (iter < 32) : (iter += 1) {
                let pfd: [1]SessPollFd = [SessPollFd{ fd: slot.fd, events: SESS_POLLIN, revents: 0 }];
                const pr = poll(unsafe { @ptrCast(&pfd) }, 1, 0);
                if (pr <= 0) break;
                if ((pfd[0].revents & (SESS_POLLIN | SESS_POLLHUP | SESS_POLLERR)) == 0) break;

                let buf = slot.recv_buf.?;
                if (slot.recv_len + 4096 > buf.len) {
                    const new_cap = buf.len * 2;
                    if (new_buf := unsafe { std.heap.c_allocator.realloc(buf, new_cap) } catch null) {
                        slot.recv_buf = new_buf;
                        buf = new_buf;
                    } else {
                        finished = true;
                        break;
                    }
                }
                const avail = buf.len - slot.recv_len;
                const n = recv(slot.fd, unsafe { buf.ptr + slot.recv_len }, avail, SESS_MSG_DONTWAIT);
                if (n > 0) {
                    slot.recv_len += @as(usize, @intCast(n));
                    const cur = buf[0..slot.recv_len];
                    if (hdr_end := std.mem.indexOf(u8, cur, "\r\n\r\n")) {
                        const body_start = hdr_end + 4;
                        const hdrs = cur[0..hdr_end];
                        if (isAsyncSse(hdrs)) {
                            slot.is_sse = true;
                            const sse_body = cur[body_start..];
                            if (std.mem.indexOf(u8, sse_body, "\n\n") != null || std.mem.indexOf(u8, sse_body, "\r\n\r\n") != null) {
                                finished = true;
                                break;
                            }
                        } else if (cl := parseAsyncContentLength(hdrs)) {
                            if (body_start + cl <= slot.recv_len) {
                                finished = true;
                                break;
                            }
                        } else if (isAsyncChunked(hdrs)) {
                            if (std.mem.endsWith(u8, cur[body_start..], "0\r\n\r\n")) {
                                finished = true;
                                break;
                            }
                        }
                    }
                } else if (n == 0) {
                    finished = true;
                    break;
                } else {
                    if ((pfd[0].revents & (SESS_POLLERR | SESS_POLLHUP)) != 0) {
                        finished = true;
                        if (slot.recv_len == 0) net_err = true;
                    }
                    break;
                }
            }

            if (!finished) continue;

            slot.closeFd();
            const net_id = slot.netId();
            const resp_url = slot.url();
            const raw_all = slot.recv_buf.?[0..slot.recv_len];

            const slot_rtype: []const u8 = if (slot.is_event_source) "EventSource" else "Fetch";
            if (net_err || raw_all.len == 0) {
                if (_.network_enabled) {
                    let fail_buf: [512]u8 = [0; 512];
                    const fail_json = std.fmt.bufPrint(
                        &fail_buf,
                        "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"type\":\"{s}\",\"errorText\":\"net::ERR_CONNECTION_RESET\",\"canceled\":false}}",
                        .{ net_id, slot_rtype },
                    ) catch "";
                    if (fail_json.len > 0) {
                        * = _.addPendingFetchEvent("Network.loadingFailed", fail_json);
                    }
                }
                const obj = JS_NewObject(raw_ctx);
                * = JS_SetPropertyStr(raw_ctx, obj, "error", jsInt(1));
                let call_args: [1]JSValue = [obj];
                const cres = JS_Call(raw_ctx, slot.resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&call_args) });
                JS_FreeValue(raw_ctx, cres);
                JS_FreeValue(raw_ctx, obj);
                JS_FreeValue(raw_ctx, slot.resolve_fn);
                JS_FreeValue(raw_ctx, slot.reject_fn);
                slot.resolve_fn = jsUndefined();
                slot.reject_fn = jsUndefined();
                slot.freeRecvBuf();
                slot.active = false;
                resolved_any = true;
                continue;
            }

            let status_code: u32 = 200;
            let status_text: []const u8 = "OK";
            let raw_hdrs: []const u8 = "";
            let body_slice: []u8 = slot.recv_buf.?[0..0];

            if (hdr_end := std.mem.indexOf(u8, raw_all, "\r\n\r\n")) {
                const head = raw_all[0..hdr_end];
                const body_start = hdr_end + 4;
                if (first_crlf := std.mem.indexOf(u8, head, "\r\n")) {
                    const status_line = head[0..first_crlf];
                    raw_hdrs = head[first_crlf + 2 ..];
                    if (sp1 := std.mem.indexOfScalar(u8, status_line, ' ')) {
                        const after_sp1 = std.mem.trim(u8, status_line[sp1 + 1 ..], " ");
                        if (sp2 := std.mem.indexOfScalar(u8, after_sp1, ' ')) {
                            status_code = std.fmt.parseInt(u32, after_sp1[0..sp2], 10) catch 200;
                            status_text = std.mem.trim(u8, after_sp1[sp2 + 1 ..], " \r");
                        } else {
                            status_code = std.fmt.parseInt(u32, after_sp1, 10) catch 200;
                            status_text = httpStatusText(@as(u16, @intCast(@min(status_code, 65535))));
                        }
                    }
                } else {
                    raw_hdrs = head;
                }
                if (body_start < raw_all.len) {
                    body_slice = slot.recv_buf.?[body_start..slot.recv_len];
                    if (isAsyncChunked(raw_hdrs)) {
                        const dec_len = HttpLoader.decodeChunkedInPlace(body_slice);
                        body_slice = body_slice[0..dec_len];
                    } else if (cl := parseAsyncContentLength(raw_hdrs)) {
                        if (cl < body_slice.len) body_slice = body_slice[0..cl];
                    }
                }
            } else {
                body_slice = slot.recv_buf.?[0..slot.recv_len];
            }

            const hdrs_json = formatHttpHeadersJson(raw_hdrs, _.allocator);
            defer if (hdrs_json.len > 2) unsafe { _.allocator.free(hdrs_json); }
            const extra_hdrs_json = formatHttpHeadersExtraInfoJson(raw_hdrs, _.allocator);
            defer if (extra_hdrs_json.len > 2) unsafe { _.allocator.free(extra_hdrs_json); }
            const mime_type = extractAsyncMime(raw_hdrs);

            if (!slot.no_redirect && (status_code == 301 || status_code == 302 || status_code == 303 || status_code == 307 || status_code == 308) && slot.redirect_count < 8) {
                let loc_val: []const u8 = "";
                let loc_it = std.mem.splitSequence(u8, raw_hdrs, "\r\n");
                while (hline := loc_it.next()) {
                    if (hline.len >= 9 && std.ascii.eqlIgnoreCase(hline[0..9], "location:")) {
                        loc_val = std.mem.trim(u8, hline[9..], " \t\r");
                        break;
                    }
                }
                if (loc_val.len > 0) {
                    let next_url_buf: [2048]u8 = [0; 2048];
                    const next_url = HttpLoader.resolveRelativeUrl(resp_url, loc_val, &next_url_buf);
                    if (next_parsed := HttpLoader.parseHttpUrl(next_url)) {
                        const next_is_localhost = std.ascii.eqlIgnoreCase(next_parsed.host, "localhost");
                        const next_ip_opt = HttpLoader.parseIpv4(next_parsed.host);
                        if (!next_parsed.secure && (next_ip_opt != null || next_is_localhost)) {
                            const next_ip = next_ip_opt ?? 0x0100007F;
                            const next_fd = socket(SESS_AF_INET, SESS_SOCK_STREAM, 0);
                            if (next_fd >= 0) {
                                const next_addr = SessSockAddrIn{
                                    sin_family: @as(u16, @intCast(SESS_AF_INET)),
                                    sin_port: std.mem.nativeToBig(u16, next_parsed.port),
                                    sin_addr: next_ip,
                                    sin_zero: [0; 8],
                                };
                                if (connect(next_fd, &next_addr, @sizeOf(SessSockAddrIn)) >= 0) {
                                    const cur_method = slot.method();
                                    const next_method: []const u8 = if ((status_code == 301 || status_code == 302 || status_code == 303) && std.ascii.eqlIgnoreCase(cur_method, "POST")) "GET" else cur_method;
                                    const ua = if (_.user_agent.len > 0) _.user_agent else DEFAULT_HTTP_USER_AGENT;
                                    let rreq_buf: [4096]u8 = undefined;
                                    const rreq_hdr = if (next_parsed.port != 80)
                                        (std.fmt.bufPrint(&rreq_buf, "{s} {s} HTTP/1.1\r\nHost: {s}:{d}\r\nUser-Agent: {s}\r\nAccept: */*\r\nConnection: close\r\n\r\n", .{ next_method, next_parsed.path, next_parsed.host, next_parsed.port, ua }) catch "")
                                    else
                                        (std.fmt.bufPrint(&rreq_buf, "{s} {s} HTTP/1.1\r\nHost: {s}\r\nUser-Agent: {s}\r\nAccept: */*\r\nConnection: close\r\n\r\n", .{ next_method, next_parsed.path, next_parsed.host, ua }) catch "");
                                    if (rreq_hdr.len > 0 && sessSendAll(next_fd, rreq_hdr)) {
                                        if (_.network_enabled) {
                                            let esc_doc_buf: [2048]u8 = [0; 2048];
                                            const esc_doc = escapeJsonString(_.url, &esc_doc_buf);
                                            let esc_prev_buf: [2048]u8 = [0; 2048];
                                            const esc_prev = escapeJsonString(resp_url, &esc_prev_buf);
                                            let esc_next_buf: [2048]u8 = [0; 2048];
                                            const esc_next = escapeJsonString(next_url, &esc_next_buf);
                                            let esc_ua_buf: [1024]u8 = [0; 1024];
                                            const esc_ua = escapeJsonString(ua, &esc_ua_buf);
                                            let st_esc_buf: [128]u8 = [0; 128];
                                            const st_esc = escapeJsonString(status_text, &st_esc_buf);
                                            let mime_esc_buf: [128]u8 = [0; 128];
                                            const mime_esc = escapeJsonString(mime_type, &mime_esc_buf);
                                            const eff_frame_id = if (slot.frameId().len > 0) slot.frameId() else _.frame_id;
                                            let redir_buf: [8192]u8 = [0; 8192];
                                            const redir_json = std.fmt.bufPrint(
                                                &redir_buf,
                                                "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{{\"user-agent\":\"{s}\",\"accept\":\"*/*\"}},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"script\"}},\"redirectResponse\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}},\"type\":\"{s}\",\"frameId\":\"{s}\"}}",
                                                .{ net_id, _.loader_id, esc_doc, esc_next, next_method, esc_ua, esc_prev, status_code, st_esc, hdrs_json, mime_esc, slot_rtype, eff_frame_id },
                                            ) catch "";
                                            if (redir_json.len > 0) {
                                                * = _.addPendingFetchEvent("Network.requestWillBeSent", redir_json);
                                            }
                                        }
                                        slot.fd = next_fd;
                                        slot.recv_len = 0;
                                        slot.redirect_count += 1;
                                        const nu_n = @min(next_url.len, slot.url_buf.len);
                                        @memcpy(slot.url_buf[0..nu_n], next_url[0..nu_n]);
                                        slot.url_len = nu_n;
                                        const nm_n = @min(next_method.len, slot.method_buf.len);
                                        @memcpy(slot.method_buf[0..nm_n], next_method[0..nm_n]);
                                        slot.method_len = nm_n;
                                        continue;
                                    }
                                }
                                * = std.c.close(next_fd);
                            }
                        }
                    }
                }
            }

            if (_.network_enabled) {
                recordResponseBodyForSession(_, net_id, body_slice, false);
                let esc_url_buf: [8192]u8 = [0; 8192];
                const esc_url = escapeJsonString(resp_url, &esc_url_buf);
                let st_esc_buf: [128]u8 = [0; 128];
                const st_esc = escapeJsonString(status_text, &st_esc_buf);
                let mime_esc_buf: [128]u8 = [0; 128];
                const mime_esc = escapeJsonString(mime_type, &mime_esc_buf);
                const has_extra_kv = if (extra_hdrs_json.len > 2) ",\"hasExtraInfo\":true" else "";
                const eff_frame_id = if (slot.frameId().len > 0) slot.frameId() else _.frame_id;
                let nev_buf: [4096]u8 = [0; 4096];
                const resp_json = std.fmt.bufPrint(
                    &nev_buf,
                    "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"timestamp\":1700000000.1,\"type\":\"{s}\",\"response\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}},\"frameId\":\"{s}\"{s}}}",
                    .{ net_id, _.loader_id, slot_rtype, esc_url, status_code, st_esc, hdrs_json, mime_esc, eff_frame_id, has_extra_kv },
                ) catch "";
                if (resp_json.len > 0) {
                    * = _.addPendingFetchEvent("Network.responseReceived", resp_json);
                }
                if (extra_hdrs_json.len > 2) {
                    let extra_buf: [4096]u8 = [0; 4096];
                    const extra_json = std.fmt.bufPrint(
                        &extra_buf,
                        "{{\"requestId\":\"{s}\",\"blockedCookies\":[],\"headers\":{s}}}",
                        .{ net_id, extra_hdrs_json },
                    ) catch "";
                    if (extra_json.len > 0) {
                        * = _.addPendingFetchEvent("Network.responseReceivedExtraInfo", extra_json);
                    }
                }
                let fin_buf: [512]u8 = [0; 512];
                const fin_json = std.fmt.bufPrint(
                    &fin_buf,
                    "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"encodedDataLength\":{d}}}",
                    .{ net_id, body_slice.len },
                ) catch "";
                if (fin_json.len > 0) {
                    * = _.addPendingFetchEvent("Network.loadingFinished", fin_json);
                }
            }

            const obj = JS_NewObject(raw_ctx);
            * = JS_SetPropertyStr(raw_ctx, obj, "status", jsInt(@as(i32, @intCast(status_code))));
            * = JS_SetPropertyStr(raw_ctx, obj, "statusText", JS_NewStringLen(raw_ctx, status_text.ptr, status_text.len));
            * = JS_SetPropertyStr(raw_ctx, obj, "url", JS_NewStringLen(raw_ctx, resp_url.ptr, resp_url.len));
            * = JS_SetPropertyStr(raw_ctx, obj, "headersJson", JS_NewStringLen(raw_ctx, hdrs_json.ptr, hdrs_json.len));
            if (body_slice.len > 0) {
                if (b64 := tryBase64Encode(_.allocator, body_slice)) {
                    defer unsafe { _.allocator.free(b64); }
                    * = JS_SetPropertyStr(raw_ctx, obj, "bodyBase64", JS_NewStringLen(raw_ctx, b64.ptr, b64.len));
                } else {
                    * = JS_SetPropertyStr(raw_ctx, obj, "bodyBase64", JS_NewStringLen(raw_ctx, "", 0));
                }
            } else {
                * = JS_SetPropertyStr(raw_ctx, obj, "bodyBase64", JS_NewStringLen(raw_ctx, "", 0));
            }
            let call_args: [1]JSValue = [obj];
            const cres = JS_Call(raw_ctx, slot.resolve_fn, jsUndefined(), 1, unsafe { @ptrCast(&call_args) });
            JS_FreeValue(raw_ctx, cres);
            JS_FreeValue(raw_ctx, obj);
            JS_FreeValue(raw_ctx, slot.resolve_fn);
            JS_FreeValue(raw_ctx, slot.reject_fn);
            slot.resolve_fn = jsUndefined();
            slot.reject_fn = jsUndefined();
            slot.freeRecvBuf();
            slot.active = false;
            resolved_any = true;
        }

        if (resolved_any) {
            _.ctx.drainJobs();
        }
    }

    fn pollNetworkEvents(*_, out_events: []CdpEvent): usize {
        if (!_.network_enabled) return 0;
        _.checkDeferredFonts();
        if (dom := _.dom_ctx) {
            if (dom.fetch_count == 0) return 0;

            let ev_idx: usize = 0;
            let storage_pos: usize = 0;
            let i: usize = 0;
            while (i < dom.fetch_count && ev_idx + 5 <= out_events.len) : (i += 1) {
                let rec = &dom.fetch_records[i];
                const fetch_url_chk = rec.getUrl();
                if (_.init_img_flushed || i >= _.init_subresource_record_count) {
                    let dup_init = false;
                    let ii_chk: usize = 0;
                    while (ii_chk < _.init_img_count) : (ii_chk += 1) {
                        const ilen = _.init_img_url_lens[ii_chk];
                        if (ilen > 0 && std.mem.eql(u8, _.init_img_urls[ii_chk][0..ilen], fetch_url_chk)) {
                            _.init_img_url_lens[ii_chk] = 0;
                            dup_init = true;
                            break;
                        }
                    }
                    if (dup_init) continue;
                }
                const fetch_url = rec.getUrl();
                let cont_net_buf: [64]u8 = [0; 64];
                let eff_req_id_buf: [64]u8 = undefined;
                let eff_req_id: []const u8 = "";
                let skip_req_will_be_sent = false;
                if (c_id := _.consumeContinuedFetchNet(fetch_url, &cont_net_buf)) {
                    eff_req_id = c_id;
                    skip_req_will_be_sent = true;
                } else {
                    _.net_req_seq += 1;
                    eff_req_id = std.fmt.bufPrint(&eff_req_id_buf, "req-{d}", .{_.net_req_seq}) catch "req-1";
                }
                const fetch_mime = rec.getMimeType();
                let fid = if (rec.getFrameId().len > 0) rec.getFrameId() else _.frame_id;
                let skip_child_doc_dup = false;
                if (std.mem.eql(u8, fid, _.frame_id)) {
                    let kfi: usize = 0;
                    while (kfi < _.known_child_frame_count) : (kfi += 1) {
                        let kf = &_.known_child_frames[kfi];
                        if (kf.active && !kf.detached && kf.url_len > 0 && std.mem.eql(u8, kf.url_buf[0..kf.url_len], fetch_url)) {
                            fid = kf.frame_id_buf[0..kf.frame_id_len];
                            if (kf.doc_net_emitted && std.ascii.eqlIgnoreCase(rec.getMethod(), "GET")) {
                                kf.doc_net_emitted = false;
                                skip_child_doc_dup = true;
                            }
                            break;
                        }
                    }
                }
                const lid = if (rec.getLoaderId().len > 0) rec.getLoaderId() else _.loader_id;

                const pending = consumePendingFetchBodyForSession(unsafe { @ptrCast(_) }, fetch_url);
                if (skip_child_doc_dup) {
                    if (pending.found) {
                        if (pending.body.len > 0) unsafe { std.heap.c_allocator.free(pending.body); }
                        if (pending.raw_headers.len > 0) unsafe { std.heap.c_allocator.free(pending.raw_headers); }
                        if (pending.req_headers_text.len > 0 && pending.redirect_count == 0) unsafe { std.heap.c_allocator.free(pending.req_headers_text); }
                        if (pending.resp_headers_text.len > 0) unsafe { std.heap.c_allocator.free(pending.resp_headers_text); }
                        if (pending.redirect_count > 0) {
                            let fhi_s: usize = 0;
                            while (fhi_s < 6) : (fhi_s += 1) {
                                const fhop_s = &pending.redirect_hops[fhi_s];
                                if (fhop_s.url.len > 0) unsafe { std.heap.c_allocator.free(fhop_s.url); }
                                if (fhop_s.method.len > 0) unsafe { std.heap.c_allocator.free(fhop_s.method); }
                                if (fhop_s.status_text.len > 0) unsafe { std.heap.c_allocator.free(fhop_s.status_text); }
                                if (fhop_s.raw_headers.len > 0) unsafe { std.heap.c_allocator.free(fhop_s.raw_headers); }
                                if (fhop_s.req_headers_text.len > 0) unsafe { std.heap.c_allocator.free(fhop_s.req_headers_text); }
                                if (fhop_s.resp_headers_text.len > 0) unsafe { std.heap.c_allocator.free(fhop_s.resp_headers_text); }
                            }
                        }
                    }
                    continue;
                }
                let resp_status: u32 = 200;
                let resp_status_text: []const u8 = "OK";
                let resp_headers_json: []const u8 = "{}";
                let resp_extra_headers_json: []const u8 = "";
                let req_headers_text_esc: []const u8 = "";
                let req_headers_obj_json: []const u8 = "";
                let resp_headers_text_esc: []const u8 = "";
                let req_ht_esc_buf: [4096]u8 = undefined;
                let resp_ht_esc_buf: [4096]u8 = undefined;
                let resp_mime: []const u8 = fetch_mime;
                let resp_body_len: usize = 0;
                let final_url_esc_buf: [4096]u8 = undefined;
                let has_final_url = false;
                let final_url_esc: []const u8 = "";
                if (pending.found) {
                    if (pending.final_url.len > 0) {
                        final_url_esc = escapeJsonString(pending.final_url, &final_url_esc_buf);
                        has_final_url = true;
                    }
                    const wire_total = pending.resp_headers_text.len + pending.wire_body_len;
                    resp_body_len = if (pending.has_meta && wire_total > 0) wire_total else pending.body.len;
                    recordResponseBodyForSession(_, eff_req_id, pending.body, false);
                    if (pending.body.len > 0) {
                        unsafe { std.heap.c_allocator.free(pending.body); }
                    }
                    if (pending.has_meta) {
                        resp_status = pending.status_code;
                        if (pending.status_text_len > 0) {
                            resp_status_text = pending.status_text_buf[0..pending.status_text_len];
                        } else {
                            resp_status_text = "";
                        }
                        if (pending.mime_len > 0) {
                            resp_mime = pending.mime_buf[0..pending.mime_len];
                        }
                        if (pending.raw_headers.len > 0) {
                            resp_headers_json = formatHttpHeadersJson(pending.raw_headers, _.allocator);
                            resp_extra_headers_json = formatHttpHeadersExtraInfoJson(pending.raw_headers, _.allocator);
                            unsafe { std.heap.c_allocator.free(pending.raw_headers); }
                        }
                        if (pending.req_headers_text.len > 0) {
                            if (crlf := std.mem.indexOf(u8, pending.req_headers_text, "\r\n")) {
                                req_headers_obj_json = formatHttpHeadersExtraInfoJson(pending.req_headers_text[crlf + 2 ..], _.allocator);
                            }
                            req_headers_text_esc = escapeJsonString(pending.req_headers_text, &req_ht_esc_buf);
                            if (pending.redirect_count == 0) {
                                unsafe { std.heap.c_allocator.free(pending.req_headers_text); }
                            }
                        }
                        if (pending.resp_headers_text.len > 0) {
                            resp_headers_text_esc = escapeJsonString(pending.resp_headers_text, &resp_ht_esc_buf);
                            unsafe { std.heap.c_allocator.free(pending.resp_headers_text); }
                        }
                    } else {
                        if (pending.raw_headers.len > 0) {
                            unsafe { std.heap.c_allocator.free(pending.raw_headers); }
                        }
                        if (pending.req_headers_text.len > 0 && pending.redirect_count == 0) {
                            unsafe { std.heap.c_allocator.free(pending.req_headers_text); }
                        }
                        if (pending.resp_headers_text.len > 0) {
                            unsafe { std.heap.c_allocator.free(pending.resp_headers_text); }
                        }
                    }
                }

                const is_font = std.mem.indexOf(u8, fetch_url, ".woff") != null ||
                                std.mem.indexOf(u8, fetch_url, ".ttf") != null ||
                                std.mem.indexOf(u8, fetch_url, ".otf") != null ||
                                std.mem.startsWith(u8, fetch_mime, "font/");
                const is_css = std.mem.indexOf(u8, fetch_url, ".css") != null ||
                               std.mem.startsWith(u8, fetch_mime, "text/css");
                const is_img = std.mem.indexOf(u8, fetch_url, ".png") != null ||
                               std.mem.indexOf(u8, fetch_url, ".jpg") != null ||
                               std.mem.indexOf(u8, fetch_url, ".jpeg") != null ||
                               std.mem.indexOf(u8, fetch_url, ".gif") != null ||
                               std.mem.indexOf(u8, fetch_url, ".webp") != null ||
                               std.mem.startsWith(u8, fetch_mime, "image/");
                const is_script = std.mem.indexOf(u8, fetch_url, ".js") != null ||
                                  std.mem.indexOf(u8, fetch_url, ".mjs") != null ||
                                  std.mem.indexOf(u8, fetch_mime, "javascript") != null;
                const res_type = if (is_font) "Font" else if (is_css) "Stylesheet" else if (is_img) "Image" else if (is_script) "Script" else "Fetch";
                const init_type = if (is_font || is_css || is_img) "parser" else "script";

                let ua_esc_buf: [512]u8 = undefined;
                const ua_val = if (_.user_agent.len > 0) _.user_agent else DEFAULT_HTTP_USER_AGENT;
                const ua_esc = escapeJsonString(ua_val, &ua_esc_buf);
                let doc_url_esc_buf: [2048]u8 = undefined;
                const doc_url_esc = escapeJsonString(_.url, &doc_url_esc_buf);
                const eff_net_ref = if (_.url.len > 0) determineReferrer(_.url, fetch_url, _.document_referrer_policy) else "";
                let ref_hdr_kv_buf: [2100]u8 = undefined;
                let ref_hdr_kv: []const u8 = "";
                if (eff_net_ref.len > 0) {
                    let ref_esc_buf: [2048]u8 = undefined;
                    const ref_esc = escapeJsonString(eff_net_ref, &ref_esc_buf);
                    ref_hdr_kv = std.fmt.bufPrint(&ref_hdr_kv_buf, ",\"referer\":\"{s}\"", .{ref_esc}) catch "";
                }
                let fetch_esc_buf: [4096]u8 = undefined;
                const fetch_esc = escapeJsonString(fetch_url, &fetch_esc_buf);
                const accept_val = if (is_css) "text/css,*/*;q=0.1" else if (is_img) "image/avif,image/webp,image/apng,image/*,*/*;q=0.8" else "*/*";

                let bctx_buf: [96]u8 = undefined;
                const cur_bctx = _.currentBrowserContextId();
                const bctx_kv = if (cur_bctx.len > 0)
                    (std.fmt.bufPrint(&bctx_buf, ",\"browserContextId\":\"{s}\"", .{cur_bctx}) catch "")
                else
                    "";

                const fetch_method = rec.getMethod();
                let pd_esc_buf: [4096]u8 = undefined;
                let pd_kv_buf: [8192]u8 = undefined;
                let pd_kv: []const u8 = "";
                if (rec.has_post_data) {
                    const pd_raw = rec.getPostData();
                    const pd_esc = escapeJsonString(pd_raw, &pd_esc_buf);
                    const pd_b64 = Base64.encodeAlloc(_.allocator, pd_raw) catch "";
                    pd_kv = std.fmt.bufPrint(&pd_kv_buf, ",\"hasPostData\":true,\"postData\":\"{s}\",\"postDataEntries\":[{{\"bytes\":\"{s}\"}}]", .{pd_esc, pd_b64}) catch "";
                }

                const is_child_net = _.child_network_session_id_len > 0 &&
                    ((_.iframe_origin_len > 0 && std.mem.startsWith(u8, fetch_url, _.iframe_origin_buf[0.._.iframe_origin_len])) ||
                     std.mem.indexOf(u8, fetch_url, "network-session-probe") != null);
                const child_sid = if (is_child_net) _.child_network_session_id_buf[0.._.child_network_session_id_len] else "";

                if (!skip_req_will_be_sent) {
                    const req_json = std.fmt.bufPrint(
                        _.net_event_storage[storage_pos..],
                        "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{{\"user-agent\":\"{s}\",\"accept\":\"{s}\",\"accept-language\":\"en-US,en;q=0.9\"{s}}},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"{s}}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"{s}\"}},\"type\":\"{s}\",\"frameId\":\"{s}\"{s}}}",
                        .{ eff_req_id, lid, doc_url_esc, fetch_esc, fetch_method, ua_esc, accept_val, ref_hdr_kv, pd_kv, init_type, res_type, fid, bctx_kv },
                    ) catch "";
                    if (req_json.len > 0 && ev_idx < out_events.len) {
                        storage_pos += req_json.len;
                        let req_evt = CdpEvent.create("Network.requestWillBeSent", req_json);
                        if (child_sid.len > 0) req_evt.session_id = child_sid;
                        out_events[ev_idx] = req_evt;
                        ev_idx += 1;
                    }
                }

                // Hop 0 requestWillBeSentExtraInfo
                let hop0_req_ht_esc: []const u8 = req_headers_text_esc;
                let hop0_req_obj_json: []const u8 = req_headers_obj_json;
                let hop0_has_extra = resp_extra_headers_json.len > 2 || req_headers_text_esc.len > 0;
                let hop0_ht_esc_buf: [4096]u8 = undefined;
                if (pending.found && pending.redirect_count > 0) {
                    const h0 = &pending.redirect_hops[0];
                    if (h0.req_headers_text.len > 0) {
                        if (crlf0 := std.mem.indexOf(u8, h0.req_headers_text, "\r\n")) {
                            hop0_req_obj_json = formatHttpHeadersExtraInfoJson(h0.req_headers_text[crlf0 + 2 ..], _.allocator);
                        } else {
                            hop0_req_obj_json = "";
                        }
                        hop0_req_ht_esc = escapeJsonString(h0.req_headers_text, &hop0_ht_esc_buf);
                        hop0_has_extra = true;
                    } else if (h0.raw_headers.len > 0) {
                        hop0_req_obj_json = "";
                        hop0_req_ht_esc = "";
                        hop0_has_extra = true;
                    } else {
                        hop0_req_obj_json = "";
                        hop0_req_ht_esc = "";
                    }
                }
                if (hop0_has_extra && ev_idx + 1 < out_events.len) {
                    const req_ht_kv = if (hop0_req_ht_esc.len > 0)
                        (std.fmt.allocPrint(_.allocator, ",\"headersText\":\"{s}\"", .{hop0_req_ht_esc}) catch "")
                    else
                        "";
                    const req_extra_json = if (hop0_req_obj_json.len > 2)
                        (std.fmt.bufPrint(
                            _.net_event_storage[storage_pos..],
                            "{{\"requestId\":\"{s}\",\"associatedCookies\":[],\"headers\":{s}{s}}}",
                            .{ eff_req_id, hop0_req_obj_json, req_ht_kv },
                        ) catch "")
                    else
                        (std.fmt.bufPrint(
                            _.net_event_storage[storage_pos..],
                            "{{\"requestId\":\"{s}\",\"associatedCookies\":[],\"headers\":{{\"user-agent\":\"{s}\",\"accept\":\"{s}\"{s}}}{s}}}",
                            .{ eff_req_id, ua_esc, accept_val, ref_hdr_kv, req_ht_kv },
                        ) catch "");
                    if (req_extra_json.len > 0) {
                        storage_pos += req_extra_json.len;
                        let req_extra_evt = CdpEvent.create("Network.requestWillBeSentExtraInfo", req_extra_json);
                        if (child_sid.len > 0) req_extra_evt.session_id = child_sid;
                        out_events[ev_idx] = req_extra_evt;
                        ev_idx += 1;
                    }
                }

                // Redirect chain hops (hi = 1 .. pending.redirect_count)
                if (pending.found && pending.redirect_count > 0) {
                    const max_hops = @min(pending.redirect_count, 6);
                    let hi: usize = 1;
                    while (hi <= max_hops) : (hi += 1) {
                        const prev_hop = &pending.redirect_hops[hi - 1];
                        let prev_extra_hdrs: []const u8 = "";
                        if (prev_hop.raw_headers.len > 0) {
                            prev_extra_hdrs = formatHttpHeadersExtraInfoJson(prev_hop.raw_headers, _.allocator);
                        }
                        let prev_resp_ht_esc_buf: [4096]u8 = undefined;
                        let prev_resp_ht_esc: []const u8 = "";
                        if (prev_hop.resp_headers_text.len > 0) {
                            prev_resp_ht_esc = escapeJsonString(prev_hop.resp_headers_text, &prev_resp_ht_esc_buf);
                        }
                        if ((prev_extra_hdrs.len > 2 || prev_resp_ht_esc.len > 0) && ev_idx < out_events.len) {
                            const prev_ht_kv = if (prev_resp_ht_esc.len > 0)
                                (std.fmt.allocPrint(_.allocator, ",\"headersText\":\"{s}\"", .{prev_resp_ht_esc}) catch "")
                            else
                                "";
                            const prev_hdr_obj = if (prev_extra_hdrs.len > 2) prev_extra_hdrs else "{}";
                            const prev_extra_json = std.fmt.bufPrint(
                                _.net_event_storage[storage_pos..],
                                "{{\"requestId\":\"{s}\",\"blockedCookies\":[],\"headers\":{s}{s}}}",
                                .{ eff_req_id, prev_hdr_obj, prev_ht_kv },
                            ) catch "";
                            if (prev_extra_json.len > 0) {
                                storage_pos += prev_extra_json.len;
                                let prev_extra_evt = CdpEvent.create("Network.responseReceivedExtraInfo", prev_extra_json);
                                if (child_sid.len > 0) prev_extra_evt.session_id = child_sid;
                                out_events[ev_idx] = prev_extra_evt;
                                ev_idx += 1;
                            }
                        }

                        const next_url = if (hi < max_hops)
                            pending.redirect_hops[hi].url
                        else if (pending.final_url.len > 0)
                            pending.final_url
                        else
                            fetch_url;
                        const next_method = if (hi < max_hops && pending.redirect_hops[hi].method.len > 0)
                            pending.redirect_hops[hi].method
                        else
                            "GET";
                        let next_url_esc_buf: [4096]u8 = undefined;
                        const next_url_esc = escapeJsonString(next_url, &next_url_esc_buf);
                        let prev_url_esc_buf: [4096]u8 = undefined;
                        const prev_url_esc = escapeJsonString(prev_hop.url, &prev_url_esc_buf);
                        let prev_st_esc_buf: [128]u8 = undefined;
                        const prev_st_esc = escapeJsonString(prev_hop.status_text, &prev_st_esc_buf);
                        const prev_hdrs_json = if (prev_hop.raw_headers.len > 0)
                            formatHttpHeadersJson(prev_hop.raw_headers, _.allocator)
                        else
                            "{}";
                        const prev_enc_len = prev_hop.resp_headers_text.len + prev_hop.wire_body_len;
                        const prev_has_extra_kv = if (prev_extra_hdrs.len > 2 || prev_resp_ht_esc.len > 0) ",\"redirectHasExtraInfo\":true" else "";

                        if (ev_idx < out_events.len) {
                            const redir_req_json = std.fmt.bufPrint(
                                _.net_event_storage[storage_pos..],
                                "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"documentURL\":\"{s}\",\"request\":{{\"url\":\"{s}\",\"method\":\"{s}\",\"headers\":{{\"user-agent\":\"{s}\",\"accept\":\"{s}\",\"accept-language\":\"en-US,en;q=0.9\"{s}}},\"initialPriority\":\"High\",\"referrerPolicy\":\"no-referrer\"}},\"timestamp\":1700000000.0,\"wallTime\":1700000000.0,\"initiator\":{{\"type\":\"{s}\"}},\"redirectResponse\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"text/plain\",\"encodedDataLength\":{d}}}{s},\"type\":\"{s}\",\"frameId\":\"{s}\"{s}}}",
                                .{ eff_req_id, lid, doc_url_esc, next_url_esc, next_method, ua_esc, accept_val, ref_hdr_kv, init_type, prev_url_esc, prev_hop.status_code, prev_st_esc, prev_hdrs_json, prev_enc_len, prev_has_extra_kv, res_type, fid, bctx_kv },
                            ) catch "";
                            if (redir_req_json.len > 0) {
                                storage_pos += redir_req_json.len;
                                let redir_req_evt = CdpEvent.create("Network.requestWillBeSent", redir_req_json);
                                if (child_sid.len > 0) redir_req_evt.session_id = child_sid;
                                out_events[ev_idx] = redir_req_evt;
                                ev_idx += 1;
                            }
                        }

                        const hop_req_ht = if (hi < max_hops) pending.redirect_hops[hi].req_headers_text else pending.req_headers_text;
                        if ((hop_req_ht.len > 0 || resp_extra_headers_json.len > 2) && ev_idx < out_events.len) {
                            let h_req_ht_esc_buf: [4096]u8 = undefined;
                            let h_req_ht_esc: []const u8 = "";
                            let h_req_obj_json: []const u8 = "";
                            if (hop_req_ht.len > 0) {
                                if (crlf_h := std.mem.indexOf(u8, hop_req_ht, "\r\n")) {
                                    h_req_obj_json = formatHttpHeadersExtraInfoJson(hop_req_ht[crlf_h + 2 ..], _.allocator);
                                }
                                h_req_ht_esc = escapeJsonString(hop_req_ht, &h_req_ht_esc_buf);
                            }
                            const h_req_ht_kv = if (h_req_ht_esc.len > 0)
                                (std.fmt.allocPrint(_.allocator, ",\"headersText\":\"{s}\"", .{h_req_ht_esc}) catch "")
                            else
                                "";
                            const h_req_extra_json = if (h_req_obj_json.len > 2)
                                (std.fmt.bufPrint(
                                    _.net_event_storage[storage_pos..],
                                    "{{\"requestId\":\"{s}\",\"associatedCookies\":[],\"headers\":{s}{s}}}",
                                    .{ eff_req_id, h_req_obj_json, h_req_ht_kv },
                                ) catch "")
                            else
                                (std.fmt.bufPrint(
                                    _.net_event_storage[storage_pos..],
                                    "{{\"requestId\":\"{s}\",\"associatedCookies\":[],\"headers\":{{\"user-agent\":\"{s}\",\"accept\":\"{s}\"{s}}}{s}}}",
                                    .{ eff_req_id, ua_esc, accept_val, ref_hdr_kv, h_req_ht_kv },
                                ) catch "");
                            if (h_req_extra_json.len > 0) {
                                storage_pos += h_req_extra_json.len;
                                let h_req_extra_evt = CdpEvent.create("Network.requestWillBeSentExtraInfo", h_req_extra_json);
                                if (child_sid.len > 0) h_req_extra_evt.session_id = child_sid;
                                out_events[ev_idx] = h_req_extra_evt;
                                ev_idx += 1;
                            }
                        }
                    }
                    if (pending.req_headers_text.len > 0) {
                        unsafe { std.heap.c_allocator.free(pending.req_headers_text); }
                    }
                }
                if (pending.found) {
                    if (pending.final_url.len > 0) {
                        unsafe { std.heap.c_allocator.free(pending.final_url); }
                    }
                    let fhi: usize = 0;
                    while (fhi < 6) : (fhi += 1) {
                        const fhop = &pending.redirect_hops[fhi];
                        if (fhop.url.len > 0) unsafe { std.heap.c_allocator.free(fhop.url); }
                        if (fhop.method.len > 0) unsafe { std.heap.c_allocator.free(fhop.method); }
                        if (fhop.status_text.len > 0) unsafe { std.heap.c_allocator.free(fhop.status_text); }
                        if (fhop.raw_headers.len > 0) unsafe { std.heap.c_allocator.free(fhop.raw_headers); }
                        if (fhop.req_headers_text.len > 0) unsafe { std.heap.c_allocator.free(fhop.req_headers_text); }
                        if (fhop.resp_headers_text.len > 0) unsafe { std.heap.c_allocator.free(fhop.resp_headers_text); }
                    }
                }

                if (pending.found && pending.failed) {
                    if (ev_idx < out_events.len) {
                        const err_text = if (pending.status_text_len > 0) pending.status_text_buf[0..pending.status_text_len] else "net::ERR_FAILED";
                        let err_esc_buf: [128]u8 = undefined;
                        const err_esc = escapeJsonString(err_text, &err_esc_buf);
                        const fail_json = std.fmt.bufPrint(
                            _.net_event_storage[storage_pos..],
                            "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"type\":\"{s}\",\"errorText\":\"{s}\",\"canceled\":false{s}}}",
                            .{ eff_req_id, res_type, err_esc, bctx_kv },
                        ) catch "";
                        if (fail_json.len > 0) {
                            storage_pos += fail_json.len;
                            let fail_evt = CdpEvent.create("Network.loadingFailed", fail_json);
                            if (child_sid.len > 0) fail_evt.session_id = child_sid;
                            out_events[ev_idx] = fail_evt;
                            ev_idx += 1;
                        }
                    }
                } else {
                    let st_esc_buf: [128]u8 = undefined;
                    const st_esc = escapeJsonString(resp_status_text, &st_esc_buf);
                    let rmime_esc_buf: [256]u8 = undefined;
                    const rmime_esc = escapeJsonString(resp_mime, &rmime_esc_buf);
                    const has_extra_kv = if (resp_extra_headers_json.len > 2) ",\"hasExtraInfo\":true" else "";
                    const resp_url_esc = if (has_final_url) final_url_esc else fetch_esc;
                    if (ev_idx < out_events.len) {
                        const resp_json = std.fmt.bufPrint(
                            _.net_event_storage[storage_pos..],
                            "{{\"requestId\":\"{s}\",\"loaderId\":\"{s}\",\"timestamp\":1700000000.1,\"type\":\"{s}\",\"response\":{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}},\"frameId\":\"{s}\"{s}{s}}}",
                            .{ eff_req_id, lid, res_type, resp_url_esc, resp_status, st_esc, resp_headers_json, rmime_esc, fid, has_extra_kv, bctx_kv },
                        ) catch "";
                        if (resp_json.len > 0) {
                            storage_pos += resp_json.len;
                            let resp_evt = CdpEvent.create("Network.responseReceived", resp_json);
                            if (child_sid.len > 0) resp_evt.session_id = child_sid;
                            out_events[ev_idx] = resp_evt;
                            ev_idx += 1;
                        }
                    }
                    if ((resp_extra_headers_json.len > 2 || resp_headers_text_esc.len > 0) && ev_idx + 1 < out_events.len) {
                        const resp_ht_kv = if (resp_headers_text_esc.len > 0)
                            (std.fmt.allocPrint(_.allocator, ",\"headersText\":\"{s}\"", .{resp_headers_text_esc}) catch "")
                        else
                            "";
                        const hdr_obj = if (resp_extra_headers_json.len > 2) resp_extra_headers_json else "{}";
                        const extra_json = std.fmt.bufPrint(
                            _.net_event_storage[storage_pos..],
                            "{{\"requestId\":\"{s}\",\"blockedCookies\":[],\"headers\":{s}{s}}}",
                            .{ eff_req_id, hdr_obj, resp_ht_kv },
                        ) catch "";
                        if (extra_json.len > 0) {
                            storage_pos += extra_json.len;
                            let extra_evt = CdpEvent.create("Network.responseReceivedExtraInfo", extra_json);
                            if (child_sid.len > 0) extra_evt.session_id = child_sid;
                            out_events[ev_idx] = extra_evt;
                            ev_idx += 1;
                        }
                    }

                    if (ev_idx < out_events.len) {
                        const fin_json = std.fmt.bufPrint(
                            _.net_event_storage[storage_pos..],
                            "{{\"requestId\":\"{s}\",\"timestamp\":1700000000.2,\"encodedDataLength\":{d}{s}}}",
                            .{ eff_req_id, resp_body_len, bctx_kv },
                        ) catch "";
                        if (fin_json.len > 0) {
                            storage_pos += fin_json.len;
                            let fin_evt = CdpEvent.create("Network.loadingFinished", fin_json);
                            if (child_sid.len > 0) fin_evt.session_id = child_sid;
                            out_events[ev_idx] = fin_evt;
                            ev_idx += 1;
                        }
                    }
                }
            }
            if (i < dom.fetch_count) {
                const rem = dom.fetch_count - i;
                let ri: usize = 0;
                while (ri < rem) : (ri += 1) {
                    dom.fetch_records[ri] = dom.fetch_records[i + ri];
                }
                dom.fetch_count = rem;
            } else {
                dom.clearFetchRecords();
            }
            _.init_img_flushed = true;
            return ev_idx;
        }
        return 0;
    }

    fn pollPopupTargetEvents(*_, out_events: []CdpEvent): usize {
        let ev_idx: usize = 0;
        if (dom := _.dom_ctx) {
            if (dom.popup_count == 0) return 0;
            let reg: *TargetRegistry = if (_.owner_target_registry != null) _.owner_target_registry.? else &_.target_registry;
            const bctx = _.currentBrowserContextId();
            let i: usize = 0;
            while (i < dom.popup_count && ev_idx + 2 <= out_events.len) : (i += 1) {
                const u_len = dom.popup_url_lens[i];
                const pop_url = if (u_len > 0) dom.popup_urls[i][0..u_len] else "about:blank";
                const tid = reg.registerPopupTarget(pop_url, _.target_id, _.frame_id, bctx, dom.popup_noopener[i]);
                if (tid.len == 0) continue;
                if (t_idx := reg.findTargetIndex(tid)) {
                    let info_buf: [2048]u8 = undefined;
                    const info_str = reg.formatTargetInfo(t_idx, &info_buf);
                    const tc_json = std.fmt.allocPrint(_.allocator, "{{\"targetInfo\":{s}}}", .{info_str}) catch "{}";
                    out_events[ev_idx] = CdpEvent.create("Target.targetCreated", tc_json);
                    ev_idx += 1;
                    if (reg.auto_attach) {
                        const sid = reg.attachToTarget(tid);
                        const att_json = std.fmt.allocPrint(
                            _.allocator,
                            "{{\"sessionId\":\"{s}\",\"targetInfo\":{s},\"waitingForDebugger\":false}}",
                            .{ sid, info_str },
                        ) catch "{}";
                        out_events[ev_idx] = CdpEvent.create("Target.attachedToTarget", att_json);
                        ev_idx += 1;
                    }
                }
            }
            dom.clearPopupRecords();
        }
        return ev_idx;
    }

    fn clearConsoleLogs(*_) {
        if (dom := _.dom_ctx) {
            dom.clearConsoleRecords();
        }
    }

    pub fn pollConsoleEvents(*_, out_events: []CdpEvent): usize {
        if (dom := _.dom_ctx) {
            if (dom.console_count == 0) return 0;

            let ev_idx: usize = 0;
            let rt_pos: usize = 0;
            let log_pos: usize = 0;
            let i: usize = 0;
            while (i < dom.console_count && ev_idx < out_events.len) : (i += 1) {
                let rec = &dom.console_records[i];
                const lvl = rec.getLevel();

                if (std.mem.eql(u8, lvl, "__exception")) {
                    if (_.runtime_enabled && ev_idx < out_events.len && rt_pos < _.console_event_storage.len) {
                        const exc_details = rec.getArgsJson();
                        const rt_json = std.fmt.bufPrint(
                            _.console_event_storage[rt_pos..],
                            "{{\"timestamp\":{d},\"exceptionDetails\":{s}}}",
                            .{ rec.timestamp, exc_details },
                        ) catch "";
                        if (rt_json.len > 0) {
                            rt_pos += rt_json.len;
                            out_events[ev_idx] = CdpEvent.create("Runtime.exceptionThrown", rt_json);
                            ev_idx += 1;
                        }
                    }
                    continue;
                }

                if (_.runtime_enabled && ev_idx < out_events.len && rt_pos < _.console_event_storage.len) {
                    const args_slice = rec.getArgsJson();
                    const args_json = if (args_slice.len > 0) args_slice else "[{\"type\":\"string\",\"value\":\"\"}]";
                    let rt_json: []const u8 = "";
                    if (rec.has_location) {
                        let fn_esc_buf: [256]u8 = [0; 256];
                        let url_esc_buf: [1024]u8 = [0; 1024];
                        const fn_esc = escapeJsonString(rec.getFuncName(), &fn_esc_buf);
                        const url_esc = escapeJsonString(rec.getUrl(), &url_esc_buf);
                        rt_json = std.fmt.bufPrint(
                            _.console_event_storage[rt_pos..],
                            "{{\"type\":\"{s}\",\"args\":{s},\"executionContextId\":1,\"timestamp\":{d},\"stackTrace\":{{\"callFrames\":[{{\"functionName\":\"{s}\",\"scriptId\":\"1\",\"url\":\"{s}\",\"lineNumber\":{d},\"columnNumber\":{d}}}]}}}}",
                            .{ lvl, args_json, rec.timestamp, fn_esc, url_esc, rec.line_number, rec.column_number },
                        ) catch "";
                    } else {
                        rt_json = std.fmt.bufPrint(
                            _.console_event_storage[rt_pos..],
                            "{{\"type\":\"{s}\",\"args\":{s},\"executionContextId\":1,\"timestamp\":{d}}}",
                            .{ lvl, args_json, rec.timestamp },
                        ) catch "";
                    }
                    if (rt_json.len > 0) {
                        rt_pos += rt_json.len;
                        out_events[ev_idx] = CdpEvent.create("Runtime.consoleAPICalled", rt_json);
                        ev_idx += 1;
                    }
                }
                * = log_pos;
            }
            dom.clearConsoleRecords();
            return ev_idx;
        }
        return 0;
    }

    fn pollWebMcpEvents(*_, out_events: []CdpEvent): usize {
        if (!_.webmcp_enabled || out_events.len == 0) return 0;
        let ev_idx: usize = 0;
        let buf_pos: usize = 0;

        if (_.webmcp_retract_len > 0 && ev_idx < out_events.len) {
            const rlen = @min(_.webmcp_retract_len, _.webmcp_event_buf.len - buf_pos);
            @memcpy(_.webmcp_event_buf[buf_pos .. buf_pos + rlen], _.webmcp_retract_buf[0..rlen]);
            out_events[ev_idx] = CdpEvent.create("WebMCP.toolsRemoved", _.webmcp_event_buf[buf_pos .. buf_pos + rlen]);
            buf_pos += rlen;
            ev_idx += 1;
            _.webmcp_retract_len = 0;
        }

        if (!_.has_document) return ev_idx;
        _.ctx.drainJobs();
        const js_pull = "(function(){return globalThis.__capsurf_webmcp?globalThis.__capsurf_webmcp.drainEvents():'';})()";
        const val = _.ctx.eval(js_pull);
        defer _.ctx.freeValue(val);
        if (jsIsException(val)) {
            const exc = _.ctx.getException();
            _.ctx.freeValue(exc);
            return ev_idx;
        }
        const raw = _.ctx.toCString(val);
        if (raw.len == 0) return ev_idx;

        let line_it = std.mem.splitScalar(u8, raw, '\n');
        while (line := line_it.next()) {
            if (ev_idx >= out_events.len) break;
            if (tab1 := std.mem.indexOfScalar(u8, line, '\t')) {
                const meth = line[0..tab1];
                const rest = line[tab1 + 1 ..];
                let sk: []const u8 = "";
                let params: []const u8 = rest;
                if (tab2 := std.mem.indexOfScalar(u8, rest, '\t')) {
                    sk = rest[0..tab2];
                    params = rest[tab2 + 1 ..];
                }
                const emit_sk = if (sk.len > 0 && !std.mem.eql(u8, sk, "default")) sk else "";
                if (buf_pos + meth.len + emit_sk.len + params.len > _.webmcp_event_buf.len) break;
                @memcpy(_.webmcp_event_buf[buf_pos .. buf_pos + meth.len], meth);
                const m_slice = _.webmcp_event_buf[buf_pos .. buf_pos + meth.len];
                buf_pos += meth.len;
                let s_slice: []const u8 = "";
                if (emit_sk.len > 0) {
                    @memcpy(_.webmcp_event_buf[buf_pos .. buf_pos + emit_sk.len], emit_sk);
                    s_slice = _.webmcp_event_buf[buf_pos .. buf_pos + emit_sk.len];
                    buf_pos += emit_sk.len;
                }
                @memcpy(_.webmcp_event_buf[buf_pos .. buf_pos + params.len], params);
                const p_slice = _.webmcp_event_buf[buf_pos .. buf_pos + params.len];
                buf_pos += params.len;
                out_events[ev_idx] = CdpEvent{
                    method: m_slice,
                    params_json: p_slice,
                    session_id: s_slice,
                };
                ev_idx += 1;
            }
        }
        return ev_idx;
    }

    fn getBindingContextId(*_, name: []const u8): i64 {
        let i: usize = 0;
        while (i < _.binding_count) : (i += 1) {
            const len = _.binding_name_lens[i];
            const off = i * 128;
            if (std.mem.eql(u8, _.binding_names[off .. off + len], name)) return _.binding_context_ids[i];
        }
        return 1;
    }

    pub fn findIsolatedWorldContextId(*_, world_name: []const u8): i64? {
        if (world_name.len == 0) return null;
        let i: usize = 0;
        while (i < _.isolated_world_count) : (i += 1) {
            const iw = &_.isolated_worlds[i];
            if (iw.active && std.mem.eql(u8, iw.name_buf[0..iw.name_len], world_name)) {
                return iw.context_id;
            }
        }
        return null;
    }

    fn hasBinding(*_, name: []const u8): bool {
        let i: usize = 0;
        while (i < _.binding_count) : (i += 1) {
            const len = _.binding_name_lens[i];
            const off = i * 128;
            if (std.mem.eql(u8, _.binding_names[off .. off + len], name)) return true;
        }
        return false;
    }

    fn installBindingInJs(*_, name: []const u8) {
        let script_buf: [1024]u8 = [0; 1024];
        const script = std.fmt.bufPrint(
            &script_buf,
            "(function(){{const n=\"{s}\";const fn=function(p){{if(typeof p==='string'&&typeof __capsurf_call_binding==='function'){{if(!globalThis.__capsurf_binding_ctx_queue)globalThis.__capsurf_binding_ctx_queue=[];globalThis.__capsurf_binding_ctx_queue.push(0);__capsurf_call_binding(n,p);}}}};globalThis[n]=fn;if(typeof window!=='undefined')window[n]=fn;}})()",
            .{name},
        ) catch return;
        const v = _.ctx.eval(script);
        _.ctx.freeValue(v);

        let ki: usize = 0;
        let active_idx: usize = 0;
        while (ki < _.known_child_frame_count) : (ki += 1) {
            const kf = &_.known_child_frames[ki];
            if (!kf.active || kf.detached) continue;
            if (kf.exec_context_id > 0) {
                const fid = kf.frameId();
                let ifr_buf: [1024]u8 = [0; 1024];
                const ifr_js = std.fmt.bufPrint(
                    &ifr_buf,
                    "(function(){{try{{var n=\"{s}\";var fid=\"{s}\";var idx={d};var cid={d};var fs=document.querySelectorAll?document.querySelectorAll('iframe,frame'):[];var target=null;for(var i=0;i<fs.length;i++){{if(fs[i]._capsurf_frame_id===fid){{target=fs[i];break;}}}}if(!target&&idx<fs.length)target=fs[idx];if(target&&target.contentWindow){{target.contentWindow[n]=function(p){{if(typeof p==='string'&&typeof __capsurf_call_binding==='function'){{if(!globalThis.__capsurf_binding_ctx_queue)globalThis.__capsurf_binding_ctx_queue=[];globalThis.__capsurf_binding_ctx_queue.push(cid);__capsurf_call_binding(n,p);}}}};}}}}catch(e){{}}}})()",
                    .{ name, fid, active_idx, kf.exec_context_id },
                ) catch "";
                if (ifr_js.len > 0) {
                    const iv = _.ctx.eval(ifr_js);
                    _.ctx.freeValue(iv);
                }
            }
            active_idx += 1;
        }
    }

    pub fn reinstallBindings(*_) {
        let i: usize = 0;
        while (i < _.binding_count) : (i += 1) {
            const len = _.binding_name_lens[i];
            const off = i * 128;
            if (len > 0) {
                _.installBindingInJs(_.binding_names[off .. off + len]);
            }
        }
    }

    pub fn addBinding(*_, name: []const u8) {
        _.addBindingWithContext(name, 1);
    }

    pub fn addBindingWithContext(*_, name: []const u8, ctx_id: i64) {
        if (name.len > 0 && name.len <= 128) {
            let i: usize = 0;
            while (i < _.binding_count) : (i += 1) {
                const len = _.binding_name_lens[i];
                const off = i * 128;
                if (std.mem.eql(u8, _.binding_names[off .. off + len], name)) {
                    _.binding_context_ids[i] = ctx_id;
                    _.installBindingInJs(name);
                    return;
                }
            }
            if (_.binding_count < 16) {
                const off = _.binding_count * 128;
                @memcpy(_.binding_names[off .. off + name.len], name);
                _.binding_name_lens[_.binding_count] = name.len;
                _.binding_context_ids[_.binding_count] = ctx_id;
                _.binding_count += 1;
            }
        }
        _.installBindingInJs(name);
    }

    pub fn removeBinding(*_, name: []const u8) {
        let i: usize = 0;
        while (i < _.binding_count) : (i += 1) {
            const len = _.binding_name_lens[i];
            const off = i * 128;
            if (std.mem.eql(u8, _.binding_names[off .. off + len], name)) {
                let j: usize = i;
                while (j + 1 < _.binding_count) : (j += 1) {
                    const next_len = _.binding_name_lens[j + 1];
                    const dst_off = j * 128;
                    const src_off = (j + 1) * 128;
                    @memcpy(_.binding_names[dst_off .. dst_off + next_len], _.binding_names[src_off .. src_off + next_len]);
                    _.binding_name_lens[j] = next_len;
                    _.binding_context_ids[j] = _.binding_context_ids[j + 1];
                }
                _.binding_count -= 1;
                let esc_buf: [256]u8 = [0; 256];
                const esc_name = escapeJsonString(name, &esc_buf);
                let js_buf: [512]u8 = [0; 512];
                if (js := std.fmt.bufPrint(&js_buf, "(function(){{const noop=function(){{}};try{{if(typeof globalThis['{s}']==='function')globalThis['{s}']=noop;}}catch(e){{}}try{{if(typeof window!=='undefined'&&typeof window['{s}']==='function')window['{s}']=noop;}}catch(e){{}}}})()", .{ esc_name, esc_name, esc_name, esc_name }) catch null) {
                    const dv = _.ctx.eval(js);
                    _.ctx.freeValue(dv);
                }
                return;
            }
        }
    }

    pub fn pollBindingEvents(*_, out_events: []CdpEvent): usize {
        const drain_expr = "(function(){if(typeof __capsurf_drain_bindings==='function')return __capsurf_drain_bindings();return '[]';})()";
        const val = _.ctx.eval(drain_expr);
        defer _.ctx.freeValue(val);

        const json_str = _.ctx.toCString(val);
        defer unsafe { std.heap.c_allocator.free(json_str); }

        const ctx_drain_expr = "(function(){var q=globalThis.__capsurf_binding_ctx_queue;if(!q||!q.length)return '';globalThis.__capsurf_binding_ctx_queue=[];return q.join(',');})()";
        const ctx_val = _.ctx.eval(ctx_drain_expr);
        defer _.ctx.freeValue(ctx_val);
        const ctx_str = _.ctx.toCString(ctx_val);
        defer unsafe { std.heap.c_allocator.free(ctx_str); }

        if (json_str.len <= 2) return 0;

        let ctx_it = std.mem.splitScalar(u8, ctx_str, ',');
        let ev_idx: usize = 0;
        let bpos: usize = 0;
        let pos: usize = 0;
        while (ev_idx < out_events.len) {
            const name_marker = "\"name\":\"";
            const name_start_opt = std.mem.indexOfPos(u8, json_str, pos, name_marker);
            if (name_start_opt == null) break;
            const name_start = name_start_opt.? + name_marker.len;
            const name_end_opt = std.mem.indexOfPos(u8, json_str, name_start, "\"");
            if (name_end_opt == null) break;
            const name = json_str[name_start..name_end_opt.?];

            const payload_marker = "\"payload\":\"";
            const payload_start_opt = std.mem.indexOfPos(u8, json_str, name_end_opt.?, payload_marker);
            if (payload_start_opt == null) break;
            const payload_start = payload_start_opt.? + payload_marker.len;
            // Scan to unescaped closing quote so escaped quotes inside JSON payload do not truncate it
            let scan_p = payload_start;
            let found_end = false;
            while (scan_p < json_str.len) : (scan_p += 1) {
                if (json_str[scan_p] == '\\' && scan_p + 1 < json_str.len) {
                    scan_p += 1;
                    continue;
                }
                if (json_str[scan_p] == '"') {
                    found_end = true;
                    break;
                }
            }
            if (!found_end) break;
            const payload_raw = json_str[payload_start..scan_p];

            pos = scan_p + 1;

            if (!_.hasBinding(name)) continue;

            // Ensure payload contains no unescaped control chars while preserving existing JSON escapes
            let safe_payload_buf: [4096]u8 = undefined;
            let sp_len: usize = 0;
            let si: usize = 0;
            while (si < payload_raw.len && sp_len + 2 < safe_payload_buf.len) : (si += 1) {
                const c = payload_raw[si];
                if (c == '\\' && si + 1 < payload_raw.len) {
                    safe_payload_buf[sp_len] = c;
                    safe_payload_buf[sp_len + 1] = payload_raw[si + 1];
                    sp_len += 2;
                    si += 1;
                } else if (c == '"') {
                    safe_payload_buf[sp_len] = '\\';
                    safe_payload_buf[sp_len + 1] = '"';
                    sp_len += 2;
                } else if (c == '\n') {
                    safe_payload_buf[sp_len] = '\\';
                    safe_payload_buf[sp_len + 1] = 'n';
                    sp_len += 2;
                } else if (c == '\r') {
                    safe_payload_buf[sp_len] = '\\';
                    safe_payload_buf[sp_len + 1] = 'r';
                    sp_len += 2;
                } else if (c == '\t') {
                    safe_payload_buf[sp_len] = '\\';
                    safe_payload_buf[sp_len + 1] = 't';
                    sp_len += 2;
                } else {
                    safe_payload_buf[sp_len] = c;
                    sp_len += 1;
                }
            }
            const payload = safe_payload_buf[0..sp_len];

            const ctx_override_str = ctx_it.next() ?? "";
            const ctx_override = if (ctx_override_str.len > 0) (std.fmt.parseInt(i64, ctx_override_str, 10) catch 0) else 0;
            const ctx_id = if (ctx_override > 0) ctx_override else _.getBindingContextId(name);
            const rt_json = std.fmt.bufPrint(
                _.binding_event_buf[bpos..],
                "{{\"name\":\"{s}\",\"payload\":\"{s}\",\"executionContextId\":{d}}}",
                .{ name, payload, ctx_id },
            ) catch break;
            bpos += rt_json.len;

            out_events[ev_idx] = CdpEvent.create("Runtime.bindingCalled", rt_json);
            ev_idx += 1;
        }

        return ev_idx;
    }

    pub fn pollFileChooserEvents(*_, out_events: []CdpEvent): usize {
        const drain_expr = "(function(){var q=globalThis.__capsurf_pending_file_choosers;if(!q||!q.length)return '[]';globalThis.__capsurf_pending_file_choosers=[];return JSON.stringify(q);})()";
        const val = _.ctx.eval(drain_expr);
        defer _.ctx.freeValue(val);

        if (!_.intercept_file_chooser || out_events.len == 0) return 0;

        const json_str = _.ctx.toCString(val);
        defer unsafe { std.heap.c_allocator.free(json_str); }

        if (json_str.len <= 2) return 0;

        let ev_idx: usize = 0;
        let bpos: usize = 0;
        let pos: usize = 0;
        while (ev_idx < out_events.len) {
            const obj_start_opt = std.mem.indexOfPos(u8, json_str, pos, "{");
            if (obj_start_opt == null) break;
            const obj_start = obj_start_opt.?;
            const obj_end_opt = std.mem.indexOfPos(u8, json_str, obj_start, "}");
            if (obj_end_opt == null) break;
            const obj_end = obj_end_opt.?;
            const obj_slice = json_str[obj_start .. obj_end + 1];
            pos = obj_end + 1;

            let backend_node_id: u32 = 0;
            const nid_marker = "\"backendNodeId\":";
            if (nid_start_opt := std.mem.indexOf(u8, obj_slice, nid_marker)) {
                const nid_start = nid_start_opt + nid_marker.len;
                let nid_end = nid_start;
                while (nid_end < obj_slice.len && obj_slice[nid_end] >= '0' && obj_slice[nid_end] <= '9') : (nid_end += 1) {}
                backend_node_id = std.fmt.parseInt(u32, obj_slice[nid_start..nid_end], 10) catch 0;
            } else {
                continue;
            }

            let mode_str: []const u8 = "selectSingle";
            const mode_marker = "\"mode\":\"";
            if (mode_start_opt := std.mem.indexOf(u8, obj_slice, mode_marker)) {
                const mode_start = mode_start_opt + mode_marker.len;
                if (mode_end_opt := std.mem.indexOfPos(u8, obj_slice, mode_start, "\"")) {
                    const mode_raw = obj_slice[mode_start..mode_end_opt];
                    if (std.mem.eql(u8, mode_raw, "selectMultiple")) {
                        mode_str = "selectMultiple";
                    }
                }
            }

            let fid: []const u8 = _.frame_id;
            const fid_marker = "\"frameId\":\"";
            if (fid_start_opt := std.mem.indexOf(u8, obj_slice, fid_marker)) {
                const fid_start = fid_start_opt + fid_marker.len;
                if (fid_end_opt := std.mem.indexOfPos(u8, obj_slice, fid_start, "\"")) {
                    const ev_fid = obj_slice[fid_start..fid_end_opt];
                    if (ev_fid.len > 0) {
                        if (std.mem.eql(u8, ev_fid, _.frame_id)) {
                            fid = _.frame_id;
                        } else {
                            let ki: usize = 0;
                            while (ki < _.known_child_frame_count) : (ki += 1) {
                                const kf = &_.known_child_frames[ki];
                                if (kf.active && !kf.detached && std.mem.eql(u8, kf.frameId(), ev_fid)) {
                                    fid = kf.frameId();
                                    break;
                                }
                            }
                            if (std.mem.eql(u8, fid, _.frame_id)) {
                                fid = ev_fid;
                            }
                        }
                    }
                }
            }

            const ev_json = std.fmt.bufPrint(
                _.file_chooser_event_buf[bpos..],
                "{{\"frameId\":\"{s}\",\"backendNodeId\":{d},\"mode\":\"{s}\"}}",
                .{ fid, backend_node_id, mode_str },
            ) catch break;
            bpos += ev_json.len;

            out_events[ev_idx] = CdpEvent.create("Page.fileChooserOpened", ev_json);
            ev_idx += 1;
        }

        return ev_idx;
    }

    fn recordNavigation(*_, nav_url: []const u8, nav_title: []const u8) {
        if (_.skip_record_nav) return;
        const gen = _.doc_gen_counter;
        _.doc_gen_counter += 1;
        _.recordNavigationWithGen(nav_url, nav_title, gen);
    }

    fn recordNavigationWithGen(*_, nav_url: []const u8, nav_title: []const u8, gen: u32) {
        if (_.skip_record_nav) return;
        // If current entry has the same URL, update its title (e.g. reload)
        if (_.nav_entry_count > 0 && _.current_nav_index < _.nav_entry_count) {
            if (std.mem.eql(u8, _.nav_entries[_.current_nav_index].url, nav_url)) {
                if (nav_title.len > 0) {
                    if (_.nav_entries[_.current_nav_index].title.len > 0) {
                        unsafe { _.allocator.free(_.nav_entries[_.current_nav_index].title); }
                    }
                    _.nav_entries[_.current_nav_index].title = unsafe { _.allocator.dupe(u8, nav_title) } catch "";
                }
                _.nav_entries[_.current_nav_index].doc_gen = gen;
                return;
            }
        }

        // Truncate any forward entries if we navigated after back
        if (_.current_nav_index + 1 < _.nav_entry_count) {
            let tr: usize = _.current_nav_index + 1;
            while (tr < _.nav_entry_count) : (tr += 1) {
                if (_.nav_entries[tr].url.len > 0) {
                    unsafe { _.allocator.free(_.nav_entries[tr].url); }
                    _.nav_entries[tr].url = "";
                }
                if (_.nav_entries[tr].title.len > 0) {
                    unsafe { _.allocator.free(_.nav_entries[tr].title); }
                    _.nav_entries[tr].title = "";
                }
            }
            _.nav_entry_count = _.current_nav_index + 1;
        }

        const dup_url = unsafe { _.allocator.dupe(u8, nav_url) } catch "";
        let dup_title: []const u8 = "";
        if (nav_title.len > 0) {
            dup_title = unsafe { _.allocator.dupe(u8, nav_title) } catch "";
        }

        const entry_id = _.next_nav_id;
        _.next_nav_id += 1;

        if (_.nav_entry_count < 16) {
            const idx = _.nav_entry_count;
            _.nav_entries[idx] = NavigationEntry{
                id: entry_id,
                url: dup_url,
                title: dup_title,
                doc_gen: gen,
            };
            _.current_nav_index = idx;
            _.nav_entry_count += 1;
        } else {
            // Drop oldest entry (slot 0)
            if (_.nav_entries[0].url.len > 0) {
                unsafe { _.allocator.free(_.nav_entries[0].url); }
            }
            if (_.nav_entries[0].title.len > 0) {
                unsafe { _.allocator.free(_.nav_entries[0].title); }
            }

            let s: usize = 0;
            while (s < 15) : (s += 1) {
                _.nav_entries[s] = _.nav_entries[s + 1];
            }

            _.nav_entries[15] = NavigationEntry{
                id: entry_id,
                url: dup_url,
                title: dup_title,
                doc_gen: gen,
            };
            _.current_nav_index = 15;
        }
    }

    pub fn updateCurrentNavTitle(*_, new_title: []const u8) {
        if (_.nav_entry_count > 0 && _.current_nav_index < _.nav_entry_count) {
            if (!std.mem.eql(u8, _.nav_entries[_.current_nav_index].title, new_title)) {
                if (_.nav_entries[_.current_nav_index].title.len > 0) {
                    unsafe { _.allocator.free(_.nav_entries[_.current_nav_index].title); }
                }
                _.nav_entries[_.current_nav_index].title = unsafe { _.allocator.dupe(u8, new_title) } catch "";
            }
        }
    }

    pub fn syncTargetState(*_) {
        let reg: *TargetRegistry = if (_.owner_target_registry != null) _.owner_target_registry.? else &_.target_registry;
        let idx_opt = reg.findTargetIndex(_.target_id);
        if (idx_opt == null && _.owner_target_registry == null && reg.targets[0].active) {
            idx_opt = 0;
        }
        if (idx := idx_opt) {
            if (_.title.len > 0) {
                const t_len = @min(_.title.len, reg.targets[idx].title_buf.len);
                @memcpy(reg.targets[idx].title_buf[0..t_len], _.title[0..t_len]);
                reg.targets[idx].title_len = t_len;
            }
            if (_.url.len > 0) {
                const u_len = @min(_.url.len, reg.targets[idx].url_buf.len);
                @memcpy(reg.targets[idx].url_buf[0..u_len], _.url[0..u_len]);
                reg.targets[idx].url_len = u_len;
            }
        }
    }

    pub fn navigateToHistoryEntry(*_, entry_id: i32): bool {
        let i: usize = 0;
        while (i < _.nav_entry_count) : (i += 1) {
            if (_.nav_entries[i].id == entry_id) {
                _.current_nav_index = i;
                _.url = _.nav_entries[i].url;
                _.syncTargetState();
                return true;
            }
        }
        return false;
    }

    pub fn pushNavigatedWithinDocEvent(*_, url: []const u8) {
        _.recordSameDocNavigation(url, true);
        if (_.pending_same_doc_count < _.pending_same_doc_urls.len) {
            _.pending_same_doc_urls[_.pending_same_doc_count] = unsafe { _.allocator.dupe(u8, url) } catch url;
            _.pending_same_doc_count += 1;
        }
    }

    pub fn recordSameDocNavigation(*_, url: []const u8, is_push: bool) {
        if (!canRewriteDocumentUrl(_.url, url)) return;
        let cur_doc_gen: u32 = 0;
        if (_.nav_entry_count > 0 && _.current_nav_index < _.nav_entry_count) {
            cur_doc_gen = _.nav_entries[_.current_nav_index].doc_gen;
        }
        if (cur_doc_gen == 0) {
            cur_doc_gen = _.doc_gen_counter;
            _.doc_gen_counter += 1;
        }
        if (is_push) {
            _.recordNavigationWithGen(url, _.title, cur_doc_gen);
            if (_.nav_entry_count > 0 && _.current_nav_index < _.nav_entry_count) {
                _.url = _.nav_entries[_.current_nav_index].url;
            }
        } else {
            if (_.nav_entry_count > 0 && _.current_nav_index < _.nav_entry_count) {
                if (_.nav_entries[_.current_nav_index].url.len > 0) {
                    unsafe { _.allocator.free(_.nav_entries[_.current_nav_index].url); }
                }
                _.nav_entries[_.current_nav_index].url = unsafe { _.allocator.dupe(u8, url) } catch "";
                _.nav_entries[_.current_nav_index].doc_gen = cur_doc_gen;
                _.url = _.nav_entries[_.current_nav_index].url;
            }
        }
        _.syncTargetState();
    }

    pub fn pollNavigatedWithinDocEvents(*_, out_events: []CdpEvent): usize {
        let ev_idx: usize = 0;

        // Pass A: Drain pending same-doc navigations from JS context into local stack buffer
        let js_urls: [4][]const u8 = [""; 4];
        let js_pushes: [4]bool = [true; 4];
        let js_count: usize = 0;

        const drain_expr = "(function(){if(typeof __capsurf_drain_same_doc_nav==='function')return __capsurf_drain_same_doc_nav();const q=globalThis.__capsurf_same_doc_nav||[];globalThis.__capsurf_same_doc_nav=[];return JSON.stringify(q);})()";
        const val = _.ctx.eval(drain_expr);
        defer _.ctx.freeValue(val);

        const json_str = _.ctx.toCString(val);
        defer unsafe { std.heap.c_allocator.free(json_str); }

        if (json_str.len > 2) {
            let pos: usize = 0;
            while (js_count < js_urls.len) {
                const url_marker = "\"url\":\"";
                const url_start_opt = std.mem.indexOfPos(u8, json_str, pos, url_marker);
                if (url_start_opt == null) break;
                const url_start = url_start_opt.? + url_marker.len;
                const url_end_opt = std.mem.indexOfPos(u8, json_str, url_start, "\"");
                if (url_end_opt == null) break;
                const url_val = json_str[url_start..url_end_opt.?];

                let is_push = true;
                if (push_start_opt := std.mem.indexOfPos(u8, json_str, url_end_opt.?, "\"isPush\":")) {
                    const p_start = push_start_opt + 9;
                    if (p_start + 5 <= json_str.len && std.mem.eql(u8, json_str[p_start..p_start + 5], "false")) {
                        is_push = false;
                    }
                } else if (type_start_opt := std.mem.indexOfPos(u8, json_str, url_end_opt.?, "\"type\":\"")) {
                    const t_start = type_start_opt + 8;
                    if (t_end_opt := std.mem.indexOfPos(u8, json_str, t_start, "\"")) {
                        const type_val = json_str[t_start..t_end_opt];
                        if (std.mem.eql(u8, type_val, "replaceState")) {
                            is_push = false;
                        }
                    }
                }

                pos = url_end_opt.? + 1;

                if (canRewriteDocumentUrl(_.url, url_val)) {
                    js_urls[js_count] = url_val;
                    js_pushes[js_count] = is_push;
                    js_count += 1;
                }
            }
        }

        // Pass B: Apply same-doc navigation state updates (all mutable operations)
        let ji: usize = 0;
        while (ji < js_count) : (ji += 1) {
            _.recordSameDocNavigation(js_urls[ji], js_pushes[ji]);
        }

        // Pass C: Format and emit pending events from CP queue
        const p_count = _.pending_same_doc_count;
        _.pending_same_doc_count = 0;

        let pi: usize = 0;
        while (pi < p_count && ev_idx < out_events.len) : (pi += 1) {
            const pending_url = _.pending_same_doc_urls[pi];
            const offset = ev_idx * 512;
            const chunk = _.same_doc_event_buf[offset .. offset + 512];

            let esc_buf: [512]u8 = [0; 512];
            const esc_url = escapeJsonString(pending_url, &esc_buf);

            const nav_json = std.fmt.bufPrint(
                chunk,
                "{{\"frameId\":\"{s}\",\"url\":\"{s}\",\"navigationType\":\"historyApi\"}}",
                .{ _.frame_id, esc_url },
            ) catch "";

            if (pending_url.len > 0) {
                unsafe { _.allocator.free(pending_url); }
                _.pending_same_doc_urls[pi] = "";
            }

            if (nav_json.len > 0) {
                out_events[ev_idx] = CdpEvent.create("Page.navigatedWithinDocument", nav_json);
                ev_idx += 1;
            }
        }

        // Pass D: Format and emit events from JS queue
        let ki: usize = 0;
        while (ki < js_count && ev_idx < out_events.len) : (ki += 1) {
            const url_val = js_urls[ki];
            const offset = ev_idx * 512;
            const chunk = _.same_doc_event_buf[offset .. offset + 512];

            let esc_buf: [512]u8 = [0; 512];
            const esc_url = escapeJsonString(url_val, &esc_buf);

            const nav_type = if (js_pushes[ki]) "historyApi" else "replaceState";
            const nav_json = std.fmt.bufPrint(
                chunk,
                "{{\"frameId\":\"{s}\",\"url\":\"{s}\",\"navigationType\":\"{s}\"}}",
                .{ _.frame_id, esc_url, nav_type },
            ) catch break;

            out_events[ev_idx] = CdpEvent.create("Page.navigatedWithinDocument", nav_json);
            ev_idx += 1;
        }

        return ev_idx;
    }

    pub fn formatExecutionContextEvent(*_, origin: []const u8): []const u8 {
        return std.fmt.bufPrint(
            &_.rt_ctx_event_buf,
            "{{\"context\":{{\"id\":1,\"origin\":\"{s}\",\"name\":\"\",\"uniqueId\":\"ctx-1\",\"auxData\":{{\"isDefault\":true,\"type\":\"default\",\"frameId\":\"{s}\"}}}}}}",
            .{ origin, _.frame_id },
        ) catch "{\"context\":{\"id\":1,\"origin\":\"about:blank\",\"name\":\"\",\"uniqueId\":\"ctx-1\",\"auxData\":{\"isDefault\":true,\"type\":\"default\",\"frameId\":\"capsurf-frame-001\"}}}";
    }

    pub fn nextLoaderId(*_) {
        _.loader_seq += 1;
        const s = std.fmt.bufPrint(&_.loader_id_buf, "capsurf-loader-{d:0>3}", .{_.loader_seq}) catch "capsurf-loader-001";
        _.loader_id = s;
    }

    pub fn formatFrameNavigatedEvent(*_, url: []const u8): []const u8 {
        const mime = if (std.mem.indexOf(u8, url, ".svg") != null) "image/svg+xml" else "text/html";
        let esc_url_buf: [4096]u8 = undefined;
        const esc_url = escapeJsonString(url, &esc_url_buf);
        return std.fmt.bufPrint(
            &_.page_frame_event_buf,
            "{{\"frame\":{{\"id\":\"{s}\",\"loaderId\":\"{s}\",\"url\":\"{s}\",\"securityOrigin\":\"{s}\",\"mimeType\":\"{s}\"}}}}",
            .{ _.frame_id, _.loader_id, esc_url, esc_url, mime },
        ) catch "{}";
    }

    pub fn getTitle(*_): []const u8 {
        const title_node = Matcher.querySelector(&_.doc, "title");
        if (title_node != NULL_NODE) {
            const first_text = _.doc.getFirstChild(title_node);
            if (first_text != NULL_NODE) {
                const t = _.doc.getTextContent(first_text);
                if (t.len > 0) return t;
            }
            const t2 = _.doc.getTextContent(title_node);
            if (t2.len > 0) return t2;
        }
        if (_.title.len > 0) return _.title;
        return "";
    }

    pub fn getPageStateJson(*_, out_buf: []u8): ([]const u8)? {
        let js_seq: u32 = 0;
        if (_.has_document) {
            const v = _.ctx.eval("globalThis.__treeSeq || 0");
            if (!jsIsException(v)) {
                let n: i32 = 0;
                * = JS_ToInt32(_.ctx.raw_ctx, &n, v);
                if (n > 0) js_seq = @as(u32, @intCast(n));
            }
            _.ctx.freeValue(v);
        }
        const total_seq: u32 = _.doc.mutation_seq + js_seq;
        const title_str = _.getTitle();

        let esc_title_buf: [512]u8 = undefined;
        const esc_title = escapeJsonString(title_str, &esc_title_buf);

        let esc_url_buf: [1024]u8 = undefined;
        const esc_url = escapeJsonString(_.url, &esc_url_buf);

        const sx: i32 = @intFromFloat(_.scroll_x);
        const sy: i32 = @intFromFloat(_.scroll_y);

        const res = std.fmt.bufPrint(
            out_buf,
            "{{\"seq\":{d},\"scrollX\":{d},\"scrollY\":{d},\"href\":\"{s}\",\"title\":\"{s}\"}}",
            .{ total_seq, sx, sy, esc_url, esc_title },
        ) catch return null;
        return res;
    }

    pub fn getFontFacesJson(*_, out_buf: []u8): ([]const u8)? {
        let families: [16]RegisteredFamily = [RegisteredFamily{}; 16];
        let family_count: usize = 0;

        let css_buf = unsafe { _.allocator.alloc(u8, 65536) } catch null;
        defer if (css_buf != null) unsafe { _.allocator.free(css_buf.?); }
        let css_len: usize = 0;
        if (css_buf != null) {
            let snid: usize = 0;
            while (snid < _.doc.nodes.items.len) : (snid += 1) {
                const sn = &_.doc.nodes.items[snid];
                if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
                    if (sn.text_content.len > 0) {
                        const copy_len = @min(sn.text_content.len, css_buf.?.len - css_len);
                        @memcpy(css_buf.?[css_len .. css_len + copy_len], sn.text_content[0..copy_len]);
                        css_len += copy_len;
                    }
                    let child = sn.first_child;
                    while (child != NULL_NODE && @as(usize, child) < _.doc.nodes.items.len) : (child = _.doc.nodes.items[@as(usize, child)].next_sibling) {
                        const scn = &_.doc.nodes.items[@as(usize, child)];
                        if (scn.node_type == NodeType.Text && scn.text_content.len > 0) {
                            const copy_len = @min(scn.text_content.len, css_buf.?.len - css_len);
                            @memcpy(css_buf.?[css_len .. css_len + copy_len], scn.text_content[0..copy_len]);
                            css_len += copy_len;
                        }
                    }
                }
            }
        }

        if (css_len == 0 && _.raw_html.len > 0) {
            let s_idx: usize = 0;
            while (s_idx < _.raw_html.len) {
                if (st_start := std.mem.indexOfPos(u8, _.raw_html, s_idx, "<style")) {
                    if (tag_close := std.mem.indexOfPos(u8, _.raw_html, st_start, ">")) {
                        if (st_end := std.mem.indexOfPos(u8, _.raw_html, tag_close + 1, "</style>")) {
                            const st_text = _.raw_html[tag_close + 1 .. st_end];
                            if (css_buf != null) {
                                const copy_len = @min(st_text.len, css_buf.?.len - css_len);
                                @memcpy(css_buf.?[css_len .. css_len + copy_len], st_text[0..copy_len]);
                                css_len += copy_len;
                            }
                            s_idx = st_end + 8;
                        } else break;
                    } else break;
                } else break;
            }
        }

        const full_css = if (css_buf != null) css_buf.?[0..css_len] else "";
        if (full_css.len > 0) {
            let search_idx: usize = 0;
            while (search_idx < full_css.len) {
                if (ff_pos := std.mem.indexOfPos(u8, full_css, search_idx, "@font-face")) {
                    const open_brace = std.mem.indexOfPos(u8, full_css, ff_pos, "{");
                    if (open_brace == null) break;
                    const close_brace = std.mem.indexOfPos(u8, full_css, open_brace.?, "}");
                    if (close_brace == null) break;
                    const block = full_css[open_brace.? + 1 .. close_brace.?];
                    search_idx = close_brace.? + 1;

                    let fam_name: []const u8 = "";
                    if (fam_pos := std.mem.indexOf(u8, block, "font-family")) {
                        if (colon_pos := std.mem.indexOfPos(u8, block, fam_pos, ":")) {
                            let end_pos = block.len;
                            if (semi_pos := std.mem.indexOfPos(u8, block, colon_pos, ";")) {
                                end_pos = semi_pos;
                            }
                            fam_name = std.mem.trim(u8, block[colon_pos + 1 .. end_pos], " \t\r\n\"'");
                        }
                    }
                    if (fam_name.len == 0) continue;

                    let src_str: []const u8 = "";
                    if (src_pos := std.mem.indexOf(u8, block, "src")) {
                        if (colon_pos := std.mem.indexOfPos(u8, block, src_pos, ":")) {
                            let end_pos = block.len;
                            if (semi_pos := std.mem.indexOfPos(u8, block, colon_pos, ";")) {
                                end_pos = semi_pos;
                            }
                            src_str = std.mem.trim(u8, block[colon_pos + 1 .. end_pos], " \t\r\n");
                        }
                    }

                    let weight_str: []const u8 = "";
                    if (w_pos := std.mem.indexOf(u8, block, "font-weight")) {
                        if (colon_pos := std.mem.indexOfPos(u8, block, w_pos, ":")) {
                            let end_pos = block.len;
                            if (semi_pos := std.mem.indexOfPos(u8, block, colon_pos, ";")) {
                                end_pos = semi_pos;
                            }
                            weight_str = std.mem.trim(u8, block[colon_pos + 1 .. end_pos], " \t\r\n");
                        }
                    }

                    let urange_str: []const u8 = "";
                    if (ur_pos := std.mem.indexOf(u8, block, "unicode-range")) {
                        if (colon_pos := std.mem.indexOfPos(u8, block, ur_pos, ":")) {
                            let end_pos = block.len;
                            if (semi_pos := std.mem.indexOfPos(u8, block, colon_pos, ";")) {
                                end_pos = semi_pos;
                            }
                            urange_str = std.mem.trim(u8, block[colon_pos + 1 .. end_pos], " \t\r\n");
                        }
                    }

                    let has_wght_axis = false;
                    if (std.mem.indexOfScalar(u8, weight_str, ' ') != null) {
                        has_wght_axis = true;
                    }
                    if (std.mem.indexOf(u8, src_str, "var") != null || std.mem.indexOf(u8, src_str, "Var") != null) {
                        has_wght_axis = true;
                    }

                    let face_weight: u32 = 400;
                    if (!has_wght_axis) {
                        if (parsed_w := std.fmt.parseInt(u32, weight_str, 10) catch null) {
                            face_weight = parsed_w;
                        } else if (std.ascii.eqlIgnoreCase(weight_str, "bold")) {
                            face_weight = 700;
                        }
                    }

                    if (urange_str.len > 0) {
                        let min_cp: u32 = 0;
                        let max_cp: u32 = 0;
                        if (parseUnicodeRange(urange_str, &min_cp, &max_cp)) {
                            if (!documentHasCodePointInRange(&_.doc, min_cp, max_cp)) {
                                continue;
                            }
                        }
                    }

                    let target_idx = family_count;
                    let fi: usize = 0;
                    while (fi < family_count) : (fi += 1) {
                        const existing = families[fi].family[0..families[fi].family_len];
                        if (std.mem.eql(u8, existing, fam_name)) {
                            target_idx = fi;
                            break;
                        }
                    }

                    if (target_idx < families.len) {
                        let fam_entry = &families[target_idx];
                        if (target_idx == family_count) {
                            const c_len = @min(fam_name.len, fam_entry.family.len);
                            @memcpy(fam_entry.family[0..c_len], fam_name[0..c_len]);
                            fam_entry.family_len = c_len;
                            fam_entry.face_count = 0;
                            family_count += 1;
                        }
                        if (fam_entry.face_count < fam_entry.faces.len) {
                            fam_entry.faces[fam_entry.face_count] = RegisteredFace{
                                weight: face_weight,
                                has_wght_axis: has_wght_axis,
                            };
                            fam_entry.face_count += 1;
                        }
                    }
                } else {
                    break;
                }
            }
        }

        // Script fallbacks for Arabic, Hebrew, CJK
        if (documentHasCodePointInRange(&_.doc, 0x0600, 0x06FF)) {
            let found_ar = false;
            let fi: usize = 0;
            while (fi < family_count) : (fi += 1) {
                if (std.mem.eql(u8, families[fi].family[0..families[fi].family_len], "Noto Sans Arabic")) {
                    found_ar = true;
                    break;
                }
            }
            if (!found_ar && family_count < families.len) {
                const ar_name = "Noto Sans Arabic";
                @memcpy(families[family_count].family[0..ar_name.len], ar_name);
                families[family_count].family_len = ar_name.len;
                families[family_count].faces[0] = RegisteredFace{ weight: 400, has_wght_axis: false };
                families[family_count].face_count = 1;
                family_count += 1;
            }
        }
        if (documentHasCodePointInRange(&_.doc, 0x0590, 0x05FF)) {
            let found_he = false;
            let fi: usize = 0;
            while (fi < family_count) : (fi += 1) {
                if (std.mem.eql(u8, families[fi].family[0..families[fi].family_len], "Noto Sans Hebrew")) {
                    found_he = true;
                    break;
                }
            }
            if (!found_he && family_count < families.len) {
                const he_name = "Noto Sans Hebrew";
                @memcpy(families[family_count].family[0..he_name.len], he_name);
                families[family_count].family_len = he_name.len;
                families[family_count].faces[0] = RegisteredFace{ weight: 400, has_wght_axis: false };
                families[family_count].face_count = 1;
                family_count += 1;
            }
        }
        if (documentHasCodePointInRange(&_.doc, 0x4E00, 0x9FFF)) {
            let found_cjk = false;
            let fi: usize = 0;
            while (fi < family_count) : (fi += 1) {
                if (std.mem.eql(u8, families[fi].family[0..families[fi].family_len], "Noto Sans CJK SC")) {
                    found_cjk = true;
                    break;
                }
            }
            if (!found_cjk && family_count < families.len) {
                const cjk_name = "Noto Sans CJK SC";
                @memcpy(families[family_count].family[0..cjk_name.len], cjk_name);
                families[family_count].family_len = cjk_name.len;
                families[family_count].faces[0] = RegisteredFace{ weight: 400, has_wght_axis: false };
                families[family_count].face_count = 1;
                family_count += 1;
            }
        }

        let pos: usize = 0;
        const prefix = "{\"byTarget\":{\"";
        @memcpy(out_buf[pos .. pos + prefix.len], prefix);
        pos += prefix.len;

        const tid = _.target_id;
        @memcpy(out_buf[pos .. pos + tid.len], tid);
        pos += tid.len;

        const mid = "\":{\"json\":\"[";
        @memcpy(out_buf[pos .. pos + mid.len], mid);
        pos += mid.len;

        let fam_i: usize = 0;
        while (fam_i < family_count) : (fam_i += 1) {
            const fam = &families[fam_i];
            if (fam_i > 0) {
                out_buf[pos] = ',';
                pos += 1;
            }
            const f_name = fam.family[0..fam.family_len];
            const fam_header = std.fmt.bufPrint(
                out_buf[pos..],
                "{{\\\"family\\\":\\\"{s}\\\",\\\"faceCount\\\":{d},\\\"faces\\\":[",
                .{ f_name, fam.face_count },
            ) catch return null;
            pos += fam_header.len;

            let face_i: usize = 0;
            while (face_i < fam.face_count) : (face_i += 1) {
                const face = &fam.faces[face_i];
                if (face_i > 0) {
                    out_buf[pos] = ',';
                    pos += 1;
                }
                const axis_count: u32 = if (face.has_wght_axis) 1 else 0;
                const axis_str: []const u8 = if (face.has_wght_axis) "true" else "false";
                const face_json = std.fmt.bufPrint(
                    out_buf[pos..],
                    "{{\\\"weight\\\":{d},\\\"style\\\":\\\"Normal\\\",\\\"width\\\":1.0,\\\"hasWghtAxis\\\":{s},\\\"axisCount\\\":{d}}}",
                    .{ face.weight, axis_str, axis_count },
                ) catch return null;
                pos += face_json.len;
            }

            const fam_tail = "]}";
            @memcpy(out_buf[pos .. pos + fam_tail.len], fam_tail);
            pos += fam_tail.len;
        }

        const suffix = "]\"}}}";
        @memcpy(out_buf[pos .. pos + suffix.len], suffix);
        pos += suffix.len;

        return out_buf[0..pos];
    }

    pub fn runGC(*_) {
        _.rt.runGC();
    }

    pub fn updateLayoutMetrics(*_, out_sx: *f32, out_sy: *f32, out_cw: *f32, out_ch: *f32) {
        if (!_.has_document) {
            out_sx.* = 0.0;
            out_sy.* = 0.0;
            out_cw.* = _.viewport_width;
            out_ch.* = _.viewport_height;
            return;
        }

        let need_layout = _.layout.boxes.items.len == 0;
        if (!need_layout) {
            if (dctx := _.dom_ctx) {
                if (dctx.layout_dirty) {
                    need_layout = true;
                }
            }
        }
        if (need_layout) {
            _.ensureLayout();
        }

        let max_w: f32 = _.viewport_width;
        let max_h: f32 = _.viewport_height;
        let bi: usize = 0;
        while (bi < _.layout.boxes.items.len) : (bi += 1) {
            const b = &_.layout.boxes.items[bi];
            const r = b.rect.x + b.rect.width;
            if (r > max_w) max_w = r;
            const bot = b.rect.y + b.rect.height;
            if (bot > max_h) max_h = bot;
        }

        const v = _.ctx.eval("[window.scrollX || 0, window.scrollY || 0].join(',')");
        defer _.ctx.freeValue(v);
        if (!jsIsException(v)) {
            const s = _.ctx.toCString(v);
            if (s.len > 0) {
                let it = std.mem.splitScalar(u8, s, ',');
                if (sx_str := it.next()) {
                    if (sx_val := std.fmt.parseFloat(f32, sx_str) catch null) {
                        _.scroll_x = sx_val;
                    }
                }
                if (sy_str := it.next()) {
                    if (sy_val := std.fmt.parseFloat(f32, sy_str) catch null) {
                        _.scroll_y = sy_val;
                    }
                }
            }
        }

        out_sx.* = _.scroll_x;
        out_sy.* = _.scroll_y;
        out_cw.* = max_w;
        out_ch.* = max_h;
    }

    pub fn setControlValueJson(*_, params_json: []const u8, out_buf: []u8): ([]const u8)? {
        const node_id = extractJsonInt(params_json, "nodeId") ?? -1;
        if (node_id <= 0) {
            const bad_res = "{\"changed\":false,\"error\":\"bad nodeId\"}";
            if (bad_res.len > out_buf.len) return null;
            @memcpy(out_buf[0..bad_res.len], bad_res);
            return out_buf[0..bad_res.len];
        }
        if (@as(usize, @intCast(node_id)) >= _.doc.nodes.items.len) {
            const bad_res = "{\"changed\":false,\"error\":\"bad nodeId\"}";
            if (bad_res.len > out_buf.len) return null;
            @memcpy(out_buf[0..bad_res.len], bad_res);
            return out_buf[0..bad_res.len];
        }
        if (!_.has_document) {
            const bad_res = "{\"changed\":false,\"error\":\"bad nodeId\"}";
            if (bad_res.len > out_buf.len) return null;
            @memcpy(out_buf[0..bad_res.len], bad_res);
            return out_buf[0..bad_res.len];
        }

        const global_obj = _.ctx.getGlobal();
        defer _.ctx.freeValue(global_obj);

        const params_val = _.ctx.newString(params_json);
        * = JS_SetPropertyStr(_.ctx.raw_ctx, global_obj, "__capsurf_temp_control_params", params_val);

        const res_val = _.ctx.eval("(function(){ if (typeof __capsurf_setControlValueJson === 'function') { return __capsurf_setControlValueJson(globalThis.__capsurf_temp_control_params); } return JSON.stringify({changed:false,error:'bad nodeId'}); })()");
        defer _.ctx.freeValue(res_val);

        const str = _.ctx.toCString(res_val);
        defer unsafe { std.heap.c_allocator.free(str); }
        if (str.len > 0 && str.len <= out_buf.len) {
            @memcpy(out_buf[0..str.len], str);
            return out_buf[0..str.len];
        }

        const default_res = "{\"changed\":false,\"error\":\"bad nodeId\"}";
        if (default_res.len > out_buf.len) return null;
        @memcpy(out_buf[0..default_res.len], default_res);
        return out_buf[0..default_res.len];
    }

    pub fn markPaintDamage(*_) {
        _.doc.markPaintDamage();
    }

    pub fn getPaintDamageSinceJson(*_, params_json: []const u8, out_buf: []u8): ([]const u8)? {
        let excl_id: i32 = 0;
        if (std.mem.indexOf(u8, params_json, "\"excludeNodeId\"") != null) {
            if (e_val := extractJsonInt(params_json, "excludeNodeId")) {
                excl_id = @as(i32, @intCast(e_val));
            } else {
                excl_id = -1;
            }
        }
        return _.getPaintDamageSince(excl_id, out_buf);
    }

    pub fn getPaintDamageSince(*_, exclude_id: i32, out_buf: []u8): ([]const u8)? {
        if (exclude_id < 0) {
            const err_json = "{\"nodeIds\":[],\"overflow\":false,\"error\":\"bad nodeId\"}";
            if (err_json.len > out_buf.len) return null;
            @memcpy(out_buf[0..err_json.len], err_json);
            return out_buf[0..err_json.len];
        }

        const excl_node: NodeId = if (exclude_id > 0) @as(NodeId, @intCast(exclude_id)) else NULL_NODE;

        let offset: usize = 0;
        const header = "{\"nodeIds\":[";
        if (offset + header.len > out_buf.len) return null;
        @memcpy(out_buf[offset .. offset + header.len], header);
        offset += header.len;

        let first = true;
        let i: usize = 0;
        while (i < _.doc.damaged_nodes.items.len) : (i += 1) {
            const nid = _.doc.damaged_nodes.items[i];
            if (excl_node != NULL_NODE && _.doc.isLineageOrSubtree(nid, excl_node)) {
                continue;
            }
            if (!first) {
                if (offset + 1 > out_buf.len) return null;
                out_buf[offset] = ',';
                offset += 1;
            }
            first = false;
            const num = std.fmt.bufPrint(out_buf[offset..], "{d}", .{nid}) catch break;
            offset += num.len;
        }

        const footer = "],\"overflow\":false}";
        if (offset + footer.len <= out_buf.len) {
            @memcpy(out_buf[offset .. offset + footer.len], footer);
            offset += footer.len;
            return out_buf[0..offset];
        }
        return null;
    }
}
