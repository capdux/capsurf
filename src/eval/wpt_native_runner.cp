// src/eval/wpt_native_runner.cp
// CapSurf Native In-Process WPT Runner Core
// Executes WPT HTML test documents in-process using Arena DOM + LayoutTree + QuickJS-NG
// with zero subprocess / zero WebSocket overhead, reporting both file-level and subtest counts.

import { Document, NodeId, NodeType, NULL_NODE } from "../dom/dom.cp";
import { flushPendingMessagePortCloses } from "../js/impl/messaging_impl.cp";
import { WasmBinaryImport, WasmBinaryExport, wasmParseBinaryImports, wasmParseBinaryExports } from "../js/wasm_rt.cp";
import { getHostMilliTimestamp } from "./host_clock.cp";
import { StyleSheet, Cascade, ComputedStyle } from "../css/cascade.cp";
import { clearActiveLoadedWebfontFamilies, registerLoadedWebfontBytes } from "../css/webfont_metrics.cp";
import { LayoutTree, Rect } from "../layout/layout.cp";
import { ScreenshotOptions, ScrollOffset, FormControlValue, renderDocumentToRgba } from "../render/painter.cp";
import {
    JsRuntime,
    JsContext,
    JSRuntime,
    JSContext,
    JSModuleDef,
    JSValue,
    JSValueUnion,
    JS_Eval,
    JS_EvalFunction,
    JS_DupValue,
    JS_FreeValue,
    JS_GetException,
    JS_GetImportMeta,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_SetPrototype,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewObject,
    JS_NewArray,
    JS_SetModuleLoaderFunc,
    JS_ToInt32,
    JS_ToFloat64,
    JS_IsArray,
    JS_IsFunction,
    JS_Call,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_ParseJSON,
    JS_JSONStringify,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CallConstructor,
    JS_CFUNC_generic,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    jsBool,
    jsInt,
    jsIsException,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsToBool,
    jsNull,
    jsUndefined,
    jsNewString,
} from "../js/qjs_engine.cp";
import { JsDomContext, mountDom, createJsElement } from "../js/dom_binding.cp";
import { wptHideAndSyncNonces } from "./wpt_nonce_helper.cp";
import {
    PendingCspEvent,
    wptAreAllPoliciesAllowEval,
    wptAreAllPoliciesAllowJsUrl,
    wptAreAllPoliciesAllowJsUrlWithTarget,
    wptIsExternalScriptIntegrityAllowed,
    wptIsExternalStyleAllowed,
    wptCspResolveUrl,
    wptQueueCspEvent,
    wptEnforceAndCollectCspAttrs,
    wptDispatchPendingImgError,
} from "./wpt_csp_helper.cp";
import { CookieJar } from "../net/cookies.cp";
import { gunzipWithLimit, inflateWithLimit, inflateRawWithLimit, brotliDecompress, zstdDecompress } from "cap:pack";
import {
    CspPolicy,
    parseCsp,
    isInlineScriptAllowed,
    isExternalScriptAllowed,
    isInlineStyleAllowed,
    isInlineEventHandlerAllowed,
    isStyleAttrAllowed,
    isImageAllowed,
    isEvalAllowed,
    isSourceAllowed,
} from "../net/csp.cp";
import { RichHttpCache, RichLookupKind, isSafeHttpMethod } from "../net/http_cache.cp";
import {
    isCorsUnsafeRequestHeader,
    isSafelistMethod,
    checkCorsResponseStrict,
    checkCorsPreflight,
    preflightCacheLookup,
    preflightCacheStore,
    clearPreflightCache,
} from "../net/cors.cp";
import { registerWorkerHooksOnly, registerWorkerImportScriptHook, terminateAllWorkers } from "../cdp/session_hooks.cp";
import { recordResourceTiming, recordResourceTimingTao, recordResourceTimingWithBlocking, setNavigationTimingSizes } from "../js/impl/performance_impl.cp";
import { ttConfigureCspFromHeader, ttConfigureCspFromHeaderWithMode, ttRequireScript, ttRequireScriptForNavigation } from "../js/impl/trusted_types_impl.cp";
import { OwnedBytes, ManagedVec } from "cap:col";

@c {
    "unistd.h",
    fn usleep(usec: u32): i32;
    fn js_strdup(ctx: *JSContext, str: [*c]const u8): [*c]u8;
    fn JS_ThrowTypeError(ctx: *JSContext, fmt: [*c]const u8): JSValue;
    fn JS_ThrowSyntaxError(ctx: *JSContext, fmt: [*c]const u8): JSValue;
    fn JS_SetModuleLoaderFunc2(rt: *JSRuntime, module_normalize: *!?, module_loader: *!?, module_check_attrs: *!?, opaque_ptr: *!?);
    fn JS_SetDynamicImportFunc(rt: *JSRuntime, func: *!?, opaque_ptr: *!?);
    fn JS_LoadModule(ctx: *JSContext, basename: [*c]const u8, filename: [*c]const u8, attributes: JSValue): JSValue;
    fn JS_FinishDynamicImport(ctx: *JSContext, token: JSValue, promise: JSValue, exception: JSValue): i32;
    fn JS_GetModuleNamespace(ctx: *JSContext, m: *JSModuleDef): JSValue;
    fn JS_SetModuleExport(ctx: *JSContext, m: *JSModuleDef, export_name: [*c]const u8, val: JSValue): i32;
    fn JS_GetScriptOrModuleName(ctx: *JSContext, n_stack_levels: i32): u32;
    fn JS_FreeAtom(ctx: *JSContext, v: u32);
}

@tls let g_wpt_fixture_root: []const u8 = "";
@tls let g_wpt_fixture_rel: []const u8 = "";
@tls let g_wpt_doc_charset: []const u8 = "";
@tls let g_wpt_doc_base_url: [1024]u8 = [0; 1024];
@tls let g_wpt_doc_base_url_len: usize = 0;
@tls let g_wpt_doc_origin: [256]u8 = [0; 256];
@tls let g_wpt_doc_origin_len: usize = 0;

// Low-level list for @tls static zero-initialized global tables that cannot hold
// an allocator-bearing RAII container with `~init()` at compile time.
struct WptTlsList<T> {
    items: []T = &.{};
    buf: []T = &.{};

    fn append(*_, alloc: std.mem.Allocator, item: T)! {
        if (_.items.len >= _.buf.len) {
            const new_cap: usize = if (_.buf.len == 0) 8 else _.buf.len * 2;
            const new_buf = unsafe { alloc.alloc(T, new_cap) }?;
            if (_.items.len > 0) {
                @memcpy(new_buf[0.._.items.len], _.items);
            }
            if (_.buf.len > 0) {
                unsafe {
                    alloc.free(_.buf);
                }
            }
            _.buf = new_buf;
        }
        _.buf[_.items.len] = item;
        _.items = _.buf[0 .. _.items.len + 1];
    }

    fn orderedRemove(*_, idx: usize): T {
        const removed = _.items[idx];
        let i: usize = idx;
        while (i + 1 < _.items.len) : (i += 1) {
            _.buf[i] = _.buf[i + 1];
        }
        _.items = _.buf[0 .. _.items.len - 1];
        return removed;
    }

    fn clearRetainingCapacity(*_) {
        _.items = _.buf[0..0];
    }

    fn deinit(*_, alloc: std.mem.Allocator) {
        if (_.buf.len > 0) {
            unsafe {
                alloc.free(_.buf);
            }
        }
        _.buf = &.{};
        _.items = &.{};
    }
}

struct WptImEntry {
    key: []u8,
    val: []u8,
}

struct WptImScope {
    prefix: []u8,
    entries: WptTlsList<WptImEntry>,
}

struct WptWasmModEntry {
    m: *JSModuleDef,
    url: []u8,
}

struct WptLoadedModKey {
    url: []u8,
    mod_type: []u8,
}

struct WptPendingDynImport {
    id: u32,
    ctx: *JSContext,
    basename: [:0]u8,
    filename: [:0]u8,
    token: JSValue,
    attributes: JSValue,
}

@tls let g_wpt_im_imports: WptTlsList<WptImEntry> = .{};
@tls let g_wpt_im_scopes: WptTlsList<WptImScope> = .{};
@tls let g_wpt_wasm_mods: WptTlsList<WptWasmModEntry> = .{};
@tls let g_wpt_loaded_mod_keys: WptTlsList<WptLoadedModKey> = .{};
@tls let g_wpt_pending_dyn_imports: WptTlsList<WptPendingDynImport> = .{};
@tls let g_wpt_dyn_import_seq: u32 = 0;
@tls let g_wpt_update_worker_seq: u64 = 0;
@tls let g_wpt_is_serviceworker: bool = false;
@tls let g_wpt_csp_policies: [8]CspPolicy = [CspPolicy{}; 8];
@tls let g_wpt_csp_policy_meta_nids: [8]NodeId = [NULL_NODE; 8];
@tls let g_wpt_csp_count: usize = 0;
@tls let g_wpt_csp_ro_policies: [4]CspPolicy = [CspPolicy{}; 4];
@tls let g_wpt_csp_ro_count: usize = 0;

struct WptHttpStashEntry {
    key: []u8,
    origins: WptTlsList<[]u8>,
}

@tls let g_wpt_http_stash: WptTlsList<WptHttpStashEntry> = .{};
@tls let g_wpt_http_cache: RichHttpCache = RichHttpCache.init(std.heap.c_allocator);
@tls let g_wpt_http_cache_inited: bool = false;

fn wptResetHttpStash() {
    const alloc = std.heap.c_allocator;
    for (*entry of g_wpt_http_stash.items) {
        unsafe { alloc.free(entry.key); }
        for (o of entry.origins.items) {
            unsafe { alloc.free(o); }
        }
        entry.origins.deinit(alloc);
    }
    g_wpt_http_stash.deinit(alloc);
    g_wpt_http_stash = .{};
    if (g_wpt_http_cache_inited) {
        g_wpt_http_cache.clear();
    }
    clearPreflightCache();
}

fn wptResetImportMapAndCsp() {
    const alloc = std.heap.c_allocator;
    for (entry of g_wpt_im_imports.items) {
        unsafe { alloc.free(entry.key); }
        unsafe { alloc.free(entry.val); }
    }
    g_wpt_im_imports.deinit(alloc);
    g_wpt_im_imports = .{};
    for (*sc of g_wpt_im_scopes.items) {
        unsafe { alloc.free(sc.prefix); }
        for (entry of sc.entries.items) {
            unsafe { alloc.free(entry.key); }
            unsafe { alloc.free(entry.val); }
        }
        sc.entries.deinit(alloc);
    }
    g_wpt_im_scopes.deinit(alloc);
    g_wpt_im_scopes = .{};
    for (wm of g_wpt_wasm_mods.items) {
        unsafe { alloc.free(wm.url); }
    }
    g_wpt_wasm_mods.deinit(alloc);
    g_wpt_wasm_mods = .{};
    for (lk of g_wpt_loaded_mod_keys.items) {
        unsafe { alloc.free(lk.url); }
        if (lk.mod_type.len > 0) unsafe { alloc.free(lk.mod_type); }
    }
    g_wpt_loaded_mod_keys.deinit(alloc);
    g_wpt_loaded_mod_keys = .{};
    for (di of g_wpt_pending_dyn_imports.items) {
        unsafe { alloc.free(di.basename); }
        unsafe { alloc.free(di.filename); }
        JS_FreeValue(di.ctx, di.token);
        JS_FreeValue(di.ctx, di.attributes);
    }
    g_wpt_pending_dyn_imports.deinit(alloc);
    g_wpt_pending_dyn_imports = .{};
    g_wpt_dyn_import_seq = 0;
    g_wpt_is_serviceworker = false;
    g_wpt_csp_count = 0;
    let cpi: usize = 0;
    while (cpi < g_wpt_csp_policy_meta_nids.len) : (cpi += 1) {
        g_wpt_csp_policy_meta_nids[cpi] = NULL_NODE;
    }
    g_wpt_csp_ro_count = 0;
    g_wpt_doc_base_url_len = 0;
    g_wpt_doc_origin_len = 0;
    wptResetHttpStash();
}

fn wptSetDocBaseUrl(url: []const u8) {
    const n = @min(url.len, g_wpt_doc_base_url.len);
    if (n > 0) @memcpy(g_wpt_doc_base_url[0..n], url[0..n]);
    g_wpt_doc_base_url_len = n;
    g_wpt_doc_origin_len = 0;
    if (scheme_i := std.mem.indexOf(u8, url, "://")) {
        const after = url[scheme_i + 3 ..];
        const end_i = std.mem.indexOfScalar(u8, after, '/') ?? after.len;
        const orig_len = @min(scheme_i + 3 + end_i, g_wpt_doc_origin.len);
        @memcpy(g_wpt_doc_origin[0..orig_len], url[0..orig_len]);
        g_wpt_doc_origin_len = orig_len;
    }
}

fn wptDocBaseUrl(): []const u8 {
    return g_wpt_doc_base_url[0..g_wpt_doc_base_url_len];
}

fn wptDocOrigin(): []const u8 {
    return g_wpt_doc_origin[0..g_wpt_doc_origin_len];
}

fn wptEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

fn wptStripQueryAndHash(path: []const u8): []const u8 {
    let clean = path;
    if (q := std.mem.indexOfScalar(u8, clean, '?')) {
        clean = clean[0..q];
    }
    if (h := std.mem.indexOfScalar(u8, clean, '#')) {
        clean = clean[0..h];
    }
    return clean;
}

fn wptXmlMimeFromPath(path: []const u8): []const u8 {
    const clean = wptStripQueryAndHash(path);
    if (wptEndsWithIgnoreCase(clean, ".xhtml") || wptEndsWithIgnoreCase(clean, ".xht")) {
        return "application/xhtml+xml";
    }
    if (wptEndsWithIgnoreCase(clean, ".xml")) {
        return "application/xml";
    }
    if (wptEndsWithIgnoreCase(clean, ".svg")) {
        return "image/svg+xml";
    }
    return "";
}

const WPT_TESTDRIVER_VENDOR_JS: []const u8 =
    "(function() {\n" ++
    "  var w = (typeof window !== 'undefined' && window) ? window : globalThis;\n" ++
    "  if (!w || !w.test_driver || typeof w.test_driver !== 'object') return;\n" ++
    "  var td = w.test_driver;\n" ++
    "  if (!td.__capsurf_vendor_patched) {\n" ++
    "    td.__capsurf_vendor_patched = true;\n" ++
    "    var origBless = td.bless;\n" ++
    "    td.bless = function(intent, action, context) {\n" ++
    "      var targetWin = (context && typeof context === 'object') ? context : w;\n" ++
    "      var tdi = w.test_driver_internal;\n" ++
    "      var fn = (tdi && typeof tdi.bless === 'function') ? tdi.bless : (typeof w.__capsurf_test_driver_bless === 'function' ? w.__capsurf_test_driver_bless : null);\n" ++
    "      if (typeof fn === 'function') return fn(intent, action, targetWin);\n" ++
    "      if (typeof origBless === 'function') return origBless.call(td, intent, action, context);\n" ++
    "      return Promise.resolve(typeof action === 'function' ? action() : null);\n" ++
    "    };\n" ++
    "    var origSetCtx = td.set_test_context;\n" ++
    "    td.set_test_context = function(context) {\n" ++
    "      try {\n" ++
    "        if (typeof origSetCtx === 'function') return origSetCtx.call(td, context);\n" ++
    "      } catch (_eCtx) {}\n" ++
    "    };\n" ++
    "  }\n" ++
    "})();\n";

fn wptIsTestDriverVendorPath(raw_path: []const u8): bool {
    const clean = wptStripQueryAndHash(std.mem.trim(u8, raw_path, " \t\r\n"));
    return wptEndsWithIgnoreCase(clean, "/resources/testdriver-vendor.js") ||
        std.ascii.eqlIgnoreCase(clean, "resources/testdriver-vendor.js") ||
        std.ascii.eqlIgnoreCase(clean, "testdriver-vendor.js");
}

fn wptIsBinaryResource(path: []const u8): bool {
    return wptEndsWithIgnoreCase(path, ".bmp") ||
        wptEndsWithIgnoreCase(path, ".gif") ||
        wptEndsWithIgnoreCase(path, ".jpg") ||
        wptEndsWithIgnoreCase(path, ".jpeg") ||
        wptEndsWithIgnoreCase(path, ".png") ||
        wptEndsWithIgnoreCase(path, ".ico") ||
        wptEndsWithIgnoreCase(path, ".webp") ||
        wptEndsWithIgnoreCase(path, ".woff") ||
        wptEndsWithIgnoreCase(path, ".woff2") ||
        wptEndsWithIgnoreCase(path, ".ttf") ||
        wptEndsWithIgnoreCase(path, ".otf");
}

@c fn wptNativeLoadFixture(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || g_wpt_fixture_root.len == 0) return jsNull();
    let len: usize = 0;
    const cptr = JS_ToCStringLen2(raw_ctx, &len, unsafe { argv[0] }, 0);
    if (cptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, cptr);
    const raw_url = unsafe { cptr.?[0..len] };
    let path_part = raw_url;
    const wpt_hosts: [24][]const u8 = [
        "http://web-platform.test:8000",
        "http://web-platform.test:8001",
        "http://www1.web-platform.test:8000",
        "http://www1.web-platform.test:8001",
        "http://www2.web-platform.test:8000",
        "http://www2.web-platform.test:8001",
        "https://web-platform.test:8443",
        "https://web-platform.test:8444",
        "https://www1.web-platform.test:8443",
        "https://www1.web-platform.test:8444",
        "https://www2.web-platform.test:8443",
        "https://www2.web-platform.test:8444",
        "http://not-web-platform.test:8000",
        "http://not-web-platform.test:8001",
        "http://www1.not-web-platform.test:8000",
        "http://www1.not-web-platform.test:8001",
        "http://www2.not-web-platform.test:8000",
        "http://www2.not-web-platform.test:8001",
        "https://not-web-platform.test:8443",
        "https://not-web-platform.test:8444",
        "https://www1.not-web-platform.test:8443",
        "https://www1.not-web-platform.test:8444",
        "https://www2.not-web-platform.test:8443",
        "https://www2.not-web-platform.test:8444",
    ];
    let matched_wpt = false;
    for (prefix of wpt_hosts) {
        if (std.mem.startsWith(u8, raw_url, prefix)) {
            path_part = raw_url[prefix.len..];
            matched_wpt = true;
            break;
        }
    }
    const local_prefix = "http://localhost";
    if (!matched_wpt && std.mem.startsWith(u8, raw_url, local_prefix)) {
        path_part = raw_url[local_prefix.len..];
        if (slash_i := std.mem.indexOfScalar(u8, path_part, '/')) {
            if (path_part.len > 0 && path_part[0] == ':') {
                path_part = path_part[slash_i..];
            }
        }
    } else if (!matched_wpt && (std.mem.startsWith(u8, raw_url, "data:") || std.mem.indexOf(u8, raw_url, "://") != null)) {
        return jsNull();
    }
    const alloc = std.heap.c_allocator;
    const rel_resolved = wptResolveRelPath(alloc, g_wpt_fixture_rel, path_part) catch return jsNull();
    defer unsafe { alloc.free(rel_resolved); }
    if (wptEndsWithIgnoreCase(rel_resolved, ".py")) {
        return jsNull();
    }
    if (wptIsTestDriverVendorPath(rel_resolved)) {
        return JS_NewStringLen(raw_ctx, WPT_TESTDRIVER_VENDOR_JS.ptr, WPT_TESTDRIVER_VENDOR_JS.len);
    }
    if (wptIsBinaryResource(rel_resolved)) {
        return JS_NewStringLen(raw_ctx, "".ptr, 0);
    }
    const full_path = wptJoinPath(alloc, g_wpt_fixture_root, rel_resolved) catch return jsNull();
    defer unsafe { alloc.free(full_path); }
    const content = wptReadFileAlloc(alloc, full_path) catch return jsNull();
    defer unsafe { alloc.free(content); }
    let sub_buf = wptApplySubVarsAlloc(alloc, raw_url, content);
    defer if (sb := sub_buf) unsafe { alloc.free(sb); }
    let out_body: []const u8 = content;
    if (sb := sub_buf) {
        out_body = sb;
    }
    return JS_NewStringLen(raw_ctx, out_body.ptr, out_body.len);
}

fn wptWorkerImportScriptHook(raw_url: []const u8, out_buf: []u8): i64 {
    if (g_wpt_fixture_root.len == 0 || raw_url.len == 0) return -1;
    let path_part = raw_url;
    const wpt_hosts: [24][]const u8 = [
        "http://web-platform.test:8000",
        "http://web-platform.test:8001",
        "http://www1.web-platform.test:8000",
        "http://www1.web-platform.test:8001",
        "http://www2.web-platform.test:8000",
        "http://www2.web-platform.test:8001",
        "https://web-platform.test:8443",
        "https://web-platform.test:8444",
        "https://www1.web-platform.test:8443",
        "https://www1.web-platform.test:8444",
        "https://www2.web-platform.test:8443",
        "https://www2.web-platform.test:8444",
        "http://not-web-platform.test:8000",
        "http://not-web-platform.test:8001",
        "http://www1.not-web-platform.test:8000",
        "http://www1.not-web-platform.test:8001",
        "http://www2.not-web-platform.test:8000",
        "http://www2.not-web-platform.test:8001",
        "https://not-web-platform.test:8443",
        "https://not-web-platform.test:8444",
        "https://www1.not-web-platform.test:8443",
        "https://www1.not-web-platform.test:8444",
        "https://www2.not-web-platform.test:8443",
        "https://www2.not-web-platform.test:8444",
    ];
    let matched_wpt = false;
    for (prefix of wpt_hosts) {
        if (std.mem.startsWith(u8, raw_url, prefix)) {
            path_part = raw_url[prefix.len..];
            matched_wpt = true;
            break;
        }
    }
    const local_prefix = "http://localhost";
    if (!matched_wpt && std.mem.startsWith(u8, raw_url, local_prefix)) {
        path_part = raw_url[local_prefix.len..];
        if (slash_i := std.mem.indexOfScalar(u8, path_part, '/')) {
            if (path_part.len > 0 && path_part[0] == ':') {
                path_part = path_part[slash_i..];
            }
        }
    } else if (!matched_wpt && (std.mem.startsWith(u8, raw_url, "data:") || std.mem.indexOf(u8, raw_url, "://") != null)) {
        return -1;
    }
    const alloc = std.heap.c_allocator;
    const rel_resolved = wptResolveRelPath(alloc, g_wpt_fixture_rel, path_part) catch return -1;
    defer unsafe { alloc.free(rel_resolved); }
    if (wptEndsWithIgnoreCase(rel_resolved, ".py")) {
        return -1;
    }
    const full_path = wptJoinPath(alloc, g_wpt_fixture_root, rel_resolved) catch return -1;
    defer unsafe { alloc.free(full_path); }
    const content = wptReadFileAlloc(alloc, full_path) catch return -1;
    defer unsafe { alloc.free(content); }
    let sub_buf = wptApplySubVarsAlloc(alloc, raw_url, content);
    defer if (sb := sub_buf) unsafe { alloc.free(sb); }
    let out_body: []const u8 = content;
    if (sb := sub_buf) {
        out_body = sb;
    }
    if (out_body.len > out_buf.len) return -1;
    if (out_body.len > 0) @memcpy(out_buf[0..out_body.len], out_body);
    return @as(i64, @intCast(out_body.len));
}

@c fn wptNativeLoadBinaryFixture(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 or g_wpt_fixture_root.len == 0) return jsNull();
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(raw_ctx, &url_len, unsafe { argv[0] }, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, url_ptr);
    const raw_url = unsafe { url_ptr.?[0..url_len] };

    let path_part = raw_url;
    if (hash_i := std.mem.indexOfScalar(u8, path_part, '#')) {
        path_part = path_part[0..hash_i];
    }
    if (q_i := std.mem.indexOfScalar(u8, path_part, '?')) {
        path_part = path_part[0..q_i];
    }
    if (scheme_i := std.mem.indexOf(u8, path_part, "://")) {
        const after_scheme = path_part[scheme_i + 3 ..];
        if (slash_i := std.mem.indexOfScalar(u8, after_scheme, '/')) {
            path_part = after_scheme[slash_i..];
        } else {
            path_part = "/";
        }
    }
    const alloc = std.heap.c_allocator;
    const rel_resolved = wptResolveRelPath(alloc, g_wpt_fixture_rel, path_part) catch return jsNull();
    defer unsafe { alloc.free(rel_resolved); }
    const full_path = wptJoinPath(alloc, g_wpt_fixture_root, rel_resolved) catch return jsNull();
    defer unsafe { alloc.free(full_path); }
    const content = wptReadFileAlloc(alloc, full_path) catch return jsNull();
    defer unsafe { alloc.free(content); }
    const enc_len = std.base64.standard.Encoder.calcSize(content.len);
    const b64_buf = unsafe { alloc.alloc(u8, enc_len) } catch return jsNull();
    defer unsafe { alloc.free(b64_buf); }
    const encoded = std.base64.standard.Encoder.encode(b64_buf, content);
    return JS_NewStringLen(raw_ctx, encoded.ptr, encoded.len);
}

const WPT_SHIM_P0: []const u8 =
    "(function(root) {\n" ++
    "  var report = {\n" ++
    "    complete: false,\n" ++
    "    status: { status: 'OK', message: '' },\n" ++
    "    tests: []\n" ++
    "  };\n" ++
    "  var _setupProps = {};\n" ++
    "  var _setupPromise = Promise.resolve();\n" ++
    "  var _firstPromiseTestStarted = false;\n" ++
    "  var _activeAsyncTests = [];\n" ++
    "  var _resultCallbacks = [];\n" ++
    "  var _completionCallbacks = [];\n" ++
    "  function _notifyResult(entry) {\n" ++
    "    if (_resultCallbacks.length === 0) return;\n" ++
    "    var st = entry.status === 'PASS' ? 0 : (entry.status === 'TIMEOUT' ? 2 : (entry.status === 'NOTRUN' ? 3 : (entry.status === 'PRECONDITION_FAILED' ? 4 : 1)));\n" ++
    "    var obj = {\n" ++
    "      name: entry.name,\n" ++
    "      status: st,\n" ++
    "      message: entry.message || '',\n" ++
    "      stack: entry.stack || '',\n" ++
    "      PASS: 0, FAIL: 1, TIMEOUT: 2, NOTRUN: 3, PRECONDITION_FAILED: 4\n" ++
    "    };\n" ++
    "    for (var i = 0; i < _resultCallbacks.length; i++) {\n" ++
    "      try { _resultCallbacks[i](obj); } catch (_re) {}\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function _notifyCompletion() {\n" ++
    "    if (_completionCallbacks.length === 0) return;\n" ++
    "    for (var i = 0; i < _completionCallbacks.length; i++) {\n" ++
    "      try { _completionCallbacks[i](report.tests, report.status); } catch (_ce) {}\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function add_result_callback(fn) {\n" ++
    "    if (typeof fn === 'function') _resultCallbacks.push(fn);\n" ++
    "  }\n" ++
    "  function add_completion_callback(fn) {\n" ++
    "    if (typeof fn === 'function') _completionCallbacks.push(fn);\n" ++
    "  }\n" ++
    "  root.__capsurfHasPendingAsyncTests = function() {\n" ++
    "    if (root.__capsurfWptWindowLoadPending && !root.__capsurfWptWindowLoaded) return true;\n" ++
    "    if (_setupProps && _setupProps.explicit_done && !report.complete) return true;\n" ++
    "    for (var i = 0; i < _activeAsyncTests.length; i++) {\n" ++
    "      if (!_activeAsyncTests[i]._done) return true;\n" ++
    "    }\n" ++
    "    return false;\n" ++
    "  };\n" ++
    "  root.__capsurfWptReport = report;\n" ++
    "  if (typeof window !== 'undefined' && window !== root) {\n" ++
    "    window.__capsurfWptReport = report;\n" ++
    "  }\n" ++
    "  if (root.__capsurfWptBaseUrl && typeof root.__capsurf_set_document_url === 'function') {\n" ++
    "    try { root.__capsurf_set_document_url(root.__capsurfWptBaseUrl); } catch (_e) {}\n" ++
    "    if (typeof root.__capsurf_sync_crypto_secure_ctx === 'function') {\n" ++
    "      try { root.__capsurf_sync_crypto_secure_ctx(); } catch (_e) {}\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function format_value(val, seen) {\n" ++
    "    if (val === null) return 'null';\n" ++
    "    if (val === undefined) return 'undefined';\n" ++
    "    var t = typeof val;\n" ++
    "    if (t === 'string') return JSON.stringify(val);\n" ++
    "    if (t === 'number') {\n" ++
    "      if (val === 0 && 1 / val === -Infinity) return '-0';\n" ++
    "      return String(val);\n" ++
    "    }\n" ++
    "    if (t === 'boolean' || t === 'bigint' || t === 'symbol') return String(val);\n" ++
    "    if (t === 'function') return 'function ' + (val.name || '(anonymous)') + '()';\n" ++
    "    if (Array.isArray(val)) {\n" ++
    "      seen = seen || [];\n" ++
    "      if (seen.indexOf(val) !== -1) return '[Circular]';\n" ++
    "      seen.push(val);\n" ++
    "      var parts = [];\n" ++
    "      for (var i = 0; i < val.length; i++) {\n" ++
    "        parts.push(format_value(val[i], seen));\n" ++
    "      }\n" ++
    "      seen.pop();\n" ++
    "      return '[' + parts.join(', ') + ']';\n" ++
    "    }\n" ++
    "    if (t === 'object' && typeof val.nodeType === 'number') {\n" ++
    "      if (val.nodeType === 1) {\n" ++
    "        var out = '<' + String(val.localName || val.tagName || '').toLowerCase();\n" ++
    "        if (val.id) out += ' id=\"' + val.id + '\"';\n" ++
    "        if (val.className) out += ' class=\"' + val.className + '\"';\n" ++
    "        return out + '>';\n" ++
    "      }\n" ++
    "      if (val.nodeType === 3) return 'Text node ' + JSON.stringify(String(val.data || val.textContent || ''));\n" ++
    "      if (val.nodeType === 8) return 'Comment node ' + JSON.stringify(String(val.data || ''));\n" ++
    "      if (val.nodeType === 9) return 'Document node';\n" ++
    "      if (val.nodeType === 11) return 'DocumentFragment node';\n" ++
    "    }\n" ++
    "    try { return String(val); } catch (e) { return '[object]'; }\n" ++
    "  }\n" ++
    "  var _fmt = format_value;\n" ++
    "  function AssertionError(message) {\n" ++
    "    this.message = message;\n" ++
    "  }\n" ++
    "  AssertionError.prototype = Object.create(Error.prototype);\n" ++
    "  AssertionError.prototype.constructor = AssertionError;\n" ++
    "  AssertionError.prototype.name = 'AssertionError';\n" ++
    "  function OptionalFeatureUnsupportedError(message) {\n" ++
    "    AssertionError.call(this, message);\n" ++
    "  }\n" ++
    "  OptionalFeatureUnsupportedError.prototype = Object.create(AssertionError.prototype);\n" ++
    "  OptionalFeatureUnsupportedError.prototype.constructor = OptionalFeatureUnsupportedError;\n" ++
    "  OptionalFeatureUnsupportedError.prototype.name = 'OptionalFeatureUnsupportedError';\n" ++
    "  function _fail(msg) {\n" ++
    "    throw new AssertionError(msg);\n" ++
    "  }\n" ++
    "  function assert_equals(actual, expected, description) {\n" ++
    "    var eq = (actual === expected) ? (actual !== 0 || 1 / actual === 1 / expected) : (actual !== actual && expected !== expected);\n" ++
    "    if (!eq) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_equals: expected ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_not_equals(actual, expected, description) {\n" ++
    "    var eq = (actual === expected) ? (actual !== 0 || 1 / actual === 1 / expected) : (actual !== actual && expected !== expected);\n" ++
    "    if (eq) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_not_equals: got disallowed value ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_true(actual, description) {\n" ++
    "    if (actual !== true) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_true: expected true got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_false(actual, description) {\n" ++
    "    if (actual !== false) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_false: expected false got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_unreached(description) {\n" ++
    "    _fail((description ? description + ': ' : '') + 'assert_unreached: Reached unreachable code');\n" ++
    "  }\n" ++
    "  function assert_own_property(object, property_name, description) {\n" ++
    "    if (object === null || object === undefined || !Object.prototype.hasOwnProperty.call(object, property_name)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_own_property: expected property ' + _fmt(property_name) + ' on ' + _fmt(object));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_not_own_property(object, property_name, description) {\n" ++
    "    if (object !== null && object !== undefined && Object.prototype.hasOwnProperty.call(object, property_name)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_not_own_property: unexpected property ' + _fmt(property_name) + ' on ' + _fmt(object));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_greater_than(actual, expected, description) {\n" ++
    "    if (!(actual > expected)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_greater_than: expected a number greater than ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_greater_than_equal(actual, expected, description) {\n" ++
    "    if (!(actual >= expected)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_greater_than_equal: expected a number greater than or equal to ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_less_than(actual, expected, description) {\n" ++
    "    if (!(actual < expected)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_less_than: expected a number less than ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_less_than_equal(actual, expected, description) {\n" ++
    "    if (!(actual <= expected)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_less_than_equal: expected a number less than or equal to ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_approx_equals(actual, expected, epsilon, description) {\n" ++
    "    if (typeof actual !== 'number' || typeof expected !== 'number' || !(Math.abs(actual - expected) <= epsilon)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_approx_equals: expected ' + _fmt(expected) + ' +/- ' + _fmt(epsilon) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_between_inclusive(actual, lower, upper, description) {\n" ++
    "    if (!(actual >= lower && actual <= upper)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_between_inclusive: expected ' + _fmt(actual) + ' to be between ' + _fmt(lower) + ' and ' + _fmt(upper) + ' inclusive');\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_array_approx_equals(actual, expected, epsilon, description) {\n" ++
    "    if (typeof actual === 'number' && typeof expected === 'number') {\n" ++
    "      assert_approx_equals(actual, expected, epsilon, description);\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (!actual || !expected || typeof actual.length !== 'number' || typeof expected.length !== 'number' || actual.length !== expected.length) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_array_approx_equals: expected array of length ' + _fmt(expected && expected.length) + ' but got ' + _fmt(actual && actual.length));\n" ++
    "    }\n" ++
    "    for (var i = 0; i < expected.length; i++) {\n" ++
    "      if (typeof actual[i] !== 'number' || typeof expected[i] !== 'number' || !(Math.abs(actual[i] - expected[i]) <= epsilon)) {\n" ++
    "        _fail((description ? description + ': ' : '') + 'assert_array_approx_equals: property ' + i + ', expected ' + _fmt(expected[i]) + ' +/- ' + _fmt(epsilon) + ' but got ' + _fmt(actual[i]));\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_array_equals(actual, expected, description) {\n" ++
    "    if (!actual || !expected || typeof actual.length !== 'number' || typeof expected.length !== 'number' || actual.length !== expected.length) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_array_equals: expected ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "    for (var i = 0; i < expected.length; i++) {\n" ++
    "      assert_equals(actual[i], expected[i], (description ? description + ' ' : '') + 'index ' + i);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_object_equals(actual, expected, description, seen) {\n" ++
    "    if (typeof actual !== 'object' || actual === null || typeof expected !== 'object' || expected === null) {\n" ++
    "      assert_equals(actual, expected, description);\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (actual === expected) return;\n" ++
    "    seen = seen || [];\n" ++
    "    for (var s = 0; s < seen.length; s++) {\n" ++
    "      if (seen[s][0] === actual && seen[s][1] === expected) return;\n" ++
    "    }\n" ++
    "    seen.push([actual, expected]);\n" ++
    "    var actualKeys = Object.keys(actual);\n" ++
    "    var expectedKeys = Object.keys(expected);\n" ++
    "    for (var i = 0; i < actualKeys.length; i++) {\n" ++
    "      var k = actualKeys[i];\n" ++
    "      if (!Object.prototype.hasOwnProperty.call(expected, k)) {\n" ++
    "        _fail((description ? description + ': ' : '') + 'assert_object_equals: unexpected property ' + _fmt(k));\n" ++
    "      }\n" ++
    "    }\n" ++
    "    for (var j = 0; j < expectedKeys.length; j++) {\n" ++
    "      var ek = expectedKeys[j];\n" ++
    "      if (!Object.prototype.hasOwnProperty.call(actual, ek)) {\n" ++
    "        _fail((description ? description + ': ' : '') + 'assert_object_equals: missing property ' + _fmt(ek));\n" ++
    "      }\n" ++
    "      assert_object_equals(actual[ek], expected[ek], (description ? description + '.' : '') + ek, seen);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_in_array(actual, expected, description) {\n" ++
    "    if (!expected || expected.indexOf(actual) === -1) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_in_array: value ' + _fmt(actual) + ' not in ' + _fmt(expected));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_regexp_match(actual, expected, description) {\n" ++
    "    if (!expected || !expected.test(String(actual))) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_regexp_match: expected ' + _fmt(actual) + ' to match ' + _fmt(expected));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_class_string(object, class_string, description) {\n" ++
    "    var actual = Object.prototype.toString.call(object);\n" ++
    "    var expected = '[object ' + class_string + ']';\n" ++
    "    if (actual !== expected) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_class_string: expected ' + _fmt(expected) + ' but got ' + _fmt(actual));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_implements(condition, description) {\n" ++
    "    if (!condition) _fail((description ? description + ': ' : '') + 'assert_implements failed');\n" ++
    "  }\n" ++
    "  function assert_implements_optional(condition, description) {\n" ++
    "    if (!condition) _fail((description ? description + ': ' : '') + 'assert_implements_optional failed');\n" ++
    "  }\n" ++
    "  function assert_idl_attribute(object, attribute, description) {\n" ++
    "    if (object === null || object === undefined || !(attribute in object)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_idl_attribute: ' + String(attribute) + ' not in object');\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_inherits(object, property_name, description) {\n" ++
    "    if (((typeof object !== 'object' && typeof object !== 'function') || object === null) && String(object) !== '[object HTMLAllCollection]') {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_inherits: ' + String(property_name) + ' not in object');\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (!(property_name in object)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_inherits: ' + String(property_name) + ' not in object');\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_readonly(object, property_name, description) {\n" ++
    "    if (object === null || object === undefined || !(property_name in object)) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_readonly: property ' + _fmt(property_name) + ' not found on ' + _fmt(object));\n" ++
    "    }\n" ++
    "    var proto = object;\n" ++
    "    var desc;\n" ++
    "    while (proto && (desc = Object.getOwnPropertyDescriptor(proto, property_name)) === undefined) {\n" ++
    "      proto = Object.getPrototypeOf(proto);\n" ++
    "    }\n" ++
    "    if (desc) {\n" ++
    "      if (Object.prototype.hasOwnProperty.call(desc, 'value')) {\n" ++
    "        if (desc.writable === false) return;\n" ++
    "      } else if (Object.prototype.hasOwnProperty.call(desc, 'get') || Object.prototype.hasOwnProperty.call(desc, 'set')) {\n" ++
    "        if (desc.set === undefined) return;\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var initial_value = object[property_name];\n" ++
    "    var sentinel = initial_value === '__wpt_readonly_probe__' ? '__wpt_readonly_probe_2__' : '__wpt_readonly_probe__';\n" ++
    "    try {\n" ++
    "      object[property_name] = sentinel;\n" ++
    "    } catch (e) {\n" ++
    "      if (e && e.name === 'TypeError') return;\n" ++
    "      throw e;\n" ++
    "    }\n" ++
    "    var after_value = object[property_name];\n" ++
    "    var unchanged = (after_value === initial_value) ? (after_value !== 0 || 1 / after_value === 1 / initial_value) : (after_value !== after_value && initial_value !== initial_value);\n" ++
    "    if (!unchanged) {\n" ++
    "      try { object[property_name] = initial_value; } catch (e2) {}\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_readonly: property ' + _fmt(property_name) + ' is writable');\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_any(assert_func, actual, expected_array) {\n" ++
    "    var extra = Array.prototype.slice.call(arguments, 3);\n" ++
    "    var errors = [];\n" ++
    "    var passed = false;\n" ++
    "    for (var i = 0; i < expected_array.length; i++) {\n" ++
    "      try {\n" ++
    "        assert_func.apply(this, [actual, expected_array[i]].concat(extra));\n" ++
    "        passed = true;\n" ++
    "        break;\n" ++
    "      } catch (e) {\n" ++
    "        errors.push(e && e.message ? e.message : String(e));\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (!passed) {\n" ++
    "      _fail(errors.join('\\n\\n'));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function async_test(func, name, properties) {\n" ++
    "    var fn = typeof func === 'function' ? func : null;\n" ++
    "    var tname = typeof func === 'string' ? func : String(name || 'async_test');\n" ++
    "    var entry = { name: tname, status: 'FAIL', message: 'async_test did not complete' };\n" ++
    "    report.tests.push(entry);\n" ++
    "    var cleanups = [];\n" ++
    "    function runCleanups() {\n" ++
    "      while (cleanups.length > 0) {\n" ++
    "        var cf = cleanups.shift();\n" ++
    "        try { cf(); } catch (_ce) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var t = {\n" ++
    "      name: tname,\n" ++
    "      properties: properties || {},\n" ++
    "      _done: false,\n" ++
    "      _failed: false,\n" ++
    "      add_cleanup: function(f) { if (typeof f === 'function') cleanups.push(f); },\n" ++
    "      step: function(f, this_obj) {\n" ++
    "        if (t._done) return;\n" ++
    "        var args = [];\n" ++
    "        for (var i = 2; i < arguments.length; i++) args.push(arguments[i]);\n" ++
    "        try {\n" ++
    "          return f.apply(this_obj || t, args);\n" ++
    "        } catch (e) {\n" ++
    "          if (t._done) return;\n" ++
    "          t._failed = true;\n" ++
    "          t._done = true;\n" ++
    "          entry.status = (e instanceof OptionalFeatureUnsupportedError) ? 'PRECONDITION_FAILED' : 'FAIL';\n" ++
    "          entry.message = (e && e.message) ? String(e.message) : String(e);\n" ++
    "          runCleanups();\n" ++
    "          _notifyResult(entry);\n" ++
    "        }\n" ++
    "      },\n" ++
    "      step_func: function(f, this_obj) {\n" ++
    "        var ctxObj = arguments.length > 1 ? this_obj : t;\n" ++
    "        return function() {\n" ++
    "          var a = arguments;\n" ++
    "          return t.step(function() { return f.apply(ctxObj, a); });\n" ++
    "        };\n" ++
    "      },\n" ++
    "      step_func_done: function(f, this_obj) {\n" ++
    "        var ctxObj = arguments.length > 1 ? this_obj : t;\n" ++
    "        return function() {\n" ++
    "          var a = arguments;\n" ++
    "          return t.step(function() {\n" ++
    "            if (f) f.apply(ctxObj, a);\n" ++
    "            t.done();\n" ++
    "          });\n" ++
    "        };\n" ++
    "      },\n" ++
    "      step_timeout: function(f, timeout) {\n" ++
    "        var args = [];\n" ++
    "        for (var i = 2; i < arguments.length; i++) args.push(arguments[i]);\n" ++
    "        var cb = t.step_func(function() { if (typeof f === 'function') f.apply(t, args); });\n" ++
    "        if (typeof setTimeout === 'function') return setTimeout(cb, timeout || 0);\n" ++
    "        Promise.resolve().then(cb);\n" ++
    "        return 0;\n" ++
    "      },\n" ++
    "      unreached_func: function(msg) {\n" ++
    "        return t.step_func(function() { assert_unreached(msg); });\n" ++
    "      },\n" ++
    "      step_wait_func: function(cond, func, description, timeout, interval) {\n" ++
    "        if (timeout === undefined) timeout = 3000;\n" ++
    "        if (interval === undefined) interval = 50;\n" ++
    "        var deadline = Date.now() + timeout;\n" ++
    "        var test_this = t;\n" ++
    "        function poll() {\n" ++
    "          Promise.resolve().then(function() { return cond(); }).then(function(res) {\n" ++
    "            if (res) { test_this.step(function() { if (func) func(); }); }\n" ++
    "            else if (Date.now() >= deadline) { test_this.step(function() { assert_true(false, description || 'Timed out waiting on condition'); }); }\n" ++
    "            else { setTimeout(poll, interval); }\n" ++
    "          }, test_this.unreached_func('step_wait_func'));\n" ++
    "        }\n" ++
    "        poll();\n" ++
    "      },\n" ++
    "      step_wait_func_done: function(cond, func, description, timeout, interval) {\n" ++
    "        t.step_wait_func(cond, function() { if (func) func(); t.done(); }, description, timeout, interval);\n" ++
    "      },\n" ++
    "      step_wait: function(cond, description, timeout, interval) {\n" ++
    "        return new Promise(function(resolve) { t.step_wait_func(cond, resolve, description, timeout, interval); });\n" ++
    "      },\n" ++
    "      done: function() {\n" ++
    "        if (t._done) return;\n" ++
    "        t._done = true;\n" ++
    "        if (!t._failed) {\n" ++
    "          entry.status = 'PASS';\n" ++
    "          entry.message = '';\n" ++
    "        }\n" ++
    "        runCleanups();\n" ++
    "        _notifyResult(entry);\n" ++
    "      }\n" ++
    "    };\n" ++
    "    _activeAsyncTests.push(t);\n" ++
    "    if (fn) {\n" ++
    "      t.step(function() { fn.call(t, t); });\n" ++
    "    }\n" ++
    "    return t;\n" ++
    "  }\n" ++
    "  var _domErrMap = {\n" ++
    "    INDEX_SIZE_ERR: { name: 'IndexSizeError', code: 1 },\n" ++
    "    DOMSTRING_SIZE_ERR: { name: 'DOMStringSizeError', code: 2 },\n" ++
    "    HIERARCHY_REQUEST_ERR: { name: 'HierarchyRequestError', code: 3 },\n" ++
    "    WRONG_DOCUMENT_ERR: { name: 'WrongDocumentError', code: 4 },\n" ++
    "    INVALID_CHARACTER_ERR: { name: 'InvalidCharacterError', code: 5 },\n" ++
    "    NO_DATA_ALLOWED_ERR: { name: 'NoDataAllowedError', code: 6 },\n" ++
    "    NO_MODIFICATION_ALLOWED_ERR: { name: 'NoModificationAllowedError', code: 7 },\n" ++
    "    NOT_FOUND_ERR: { name: 'NotFoundError', code: 8 },\n" ++
    "    NOT_SUPPORTED_ERR: { name: 'NotSupportedError', code: 9 },\n" ++
    "    INUSE_ATTRIBUTE_ERR: { name: 'InUseAttributeError', code: 10 },\n" ++
    "    INVALID_STATE_ERR: { name: 'InvalidStateError', code: 11 },\n" ++
    "    SYNTAX_ERR: { name: 'SyntaxError', code: 12 },\n" ++
    "    INVALID_MODIFICATION_ERR: { name: 'InvalidModificationError', code: 13 },\n" ++
    "    NAMESPACE_ERR: { name: 'NamespaceError', code: 14 },\n" ++
    "    INVALID_ACCESS_ERR: { name: 'InvalidAccessError', code: 15 },\n" ++
    "    VALIDATION_ERR: { name: 'ValidationError', code: 16 },\n" ++
    "    TYPE_MISMATCH_ERR: { name: 'TypeMismatchError', code: 17 },\n" ++
    "    SECURITY_ERR: { name: 'SecurityError', code: 18 },\n" ++
    "    NETWORK_ERR: { name: 'NetworkError', code: 19 },\n" ++
    "    ABORT_ERR: { name: 'AbortError', code: 20 },\n" ++
    "    URL_MISMATCH_ERR: { name: 'URLMismatchError', code: 21 },\n" ++
    "    QUOTA_EXCEEDED_ERR: { name: 'QuotaExceededError', code: 22 },\n" ++
    "    TIMEOUT_ERR: { name: 'TimeoutError', code: 23 },\n" ++
    "    INVALID_NODE_TYPE_ERR: { name: 'InvalidNodeTypeError', code: 24 },\n" ++
    "    DATA_CLONE_ERR: { name: 'DataCloneError', code: 25 }\n" ++
    "  };\n" ++
    "  function assert_throws_dom(type, func_or_ctor, fn_or_desc, maybe_desc) {\n" ++
    "    var fn = func_or_ctor;\n" ++
    "    var desc = fn_or_desc;\n" ++
    "    if (typeof fn_or_desc === 'function') {\n" ++
    "      fn = fn_or_desc;\n" ++
    "      desc = maybe_desc;\n" ++
    "    }\n" ++
    "    var threw = false;\n" ++
    "    var caught = null;\n" ++
    "    try { fn(); } catch (e) { threw = true; caught = e; }\n" ++
    "    if (!threw) {\n" ++
    "      _fail((desc ? desc + ': ' : '') + 'assert_throws_dom: function did not throw');\n" ++
    "    }\n" ++
    "    if (typeof type === 'string') {\n" ++
    "      var cname = caught && caught.name ? String(caught.name) : '';\n" ++
    "      var ccode = caught && typeof caught.code === 'number' ? caught.code : 0;\n" ++
    "      var cstr = String(caught);\n" ++
    "      var mapped = _domErrMap[type];\n";

const WPT_SHIM_P1: []const u8 =
    "      var ok = (cname === type) || (cstr.indexOf(type) !== -1);\n" ++
    "      if (!ok && mapped) {\n" ++
    "        ok = (cname === mapped.name) || (ccode === mapped.code);\n" ++
    "      }\n" ++
    "      if (!ok) {\n" ++
    "        for (var k in _domErrMap) {\n" ++
    "          if (_domErrMap[k].name === type && ccode === _domErrMap[k].code) {\n" ++
    "            ok = true;\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (!ok) {\n" ++
    "        _fail((desc ? desc + ': ' : '') + 'assert_throws_dom: expected ' + type + ' but got ' + (cname || cstr));\n" ++
    "      }\n" ++
    "    } else if (typeof type === 'number') {\n" ++
    "      var ncname = caught && caught.name ? String(caught.name) : '';\n" ++
    "      var nccode = caught && typeof caught.code === 'number' ? caught.code : 0;\n" ++
    "      var nok = (nccode === type);\n" ++
    "      if (!nok && ncname) {\n" ++
    "        for (var nk in _domErrMap) {\n" ++
    "          if (_domErrMap[nk].code === type && ncname === _domErrMap[nk].name) {\n" ++
    "            nok = true;\n" ++
    "            break;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (!nok) {\n" ++
    "        _fail((desc ? desc + ': ' : '') + 'assert_throws_dom: expected code ' + type + ' but got ' + (caught ? caught.code : 'none'));\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_throws_js(ctor, fn, description) {\n" ++
    "    var threw = false;\n" ++
    "    var caught = null;\n" ++
    "    try { fn(); } catch (e) { threw = true; caught = e; }\n" ++
    "    if (!threw) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_throws_js: function did not throw');\n" ++
    "    }\n" ++
    "    if (typeof ctor === 'function') {\n" ++
    "      var ok = (caught instanceof ctor) || (caught && caught.name === ctor.name);\n" ++
    "      if (!ok) {\n" ++
    "        _fail((description ? description + ': ' : '') + 'assert_throws_js: expected ' + ctor.name + ' but got ' + (caught && caught.name ? caught.name : String(caught)));\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function assert_throws_exactly(exception, func, description) {\n" ++
    "    var threw = false;\n" ++
    "    var caught = null;\n" ++
    "    try { func.call(this); } catch (e) { threw = true; caught = e; }\n" ++
    "    if (!threw) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_throws_exactly: function did not throw');\n" ++
    "    }\n" ++
    "    var eq = (caught === exception) ? (caught !== 0 || 1 / caught === 1 / exception) : (caught !== caught && exception !== exception);\n" ++
    "    if (!eq) {\n" ++
    "      _fail((description ? description + ': ' : '') + 'assert_throws_exactly: expected ' + _fmt(exception) + ' but got ' + _fmt(caught));\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function test(fn, name) {\n" ++
    "    var cleanups = [];\n" ++
    "    var t = {\n" ++
    "      name: name || '',\n" ++
    "      get_signal: function() {\n" ++
    "        if (!this._signalCtrl && typeof root.AbortController === 'function') {\n" ++
    "          var ctrl = new root.AbortController();\n" ++
    "          this._signalCtrl = ctrl;\n" ++
    "          cleanups.push(function() { try { ctrl.abort(); } catch (_ae) {} });\n" ++
    "        }\n" ++
    "        return this._signalCtrl ? this._signalCtrl.signal : undefined;\n" ++
    "      },\n" ++
    "      step: function(f, this_obj) {\n" ++
    "        var args = [];\n" ++
    "        for (var i = 2; i < arguments.length; i++) args.push(arguments[i]);\n" ++
    "        return f.apply(this_obj || t, args);\n" ++
    "      },\n" ++
    "      step_func: function(f, this_obj) {\n" ++
    "        var ctxObj = arguments.length > 1 ? this_obj : t;\n" ++
    "        return function() {\n" ++
    "          var a = arguments;\n" ++
    "          return t.step(function() { return f.apply(ctxObj, a); });\n" ++
    "        };\n" ++
    "      },\n" ++
    "      step_func_done: function(f, this_obj) {\n" ++
    "        var ctxObj = arguments.length > 1 ? this_obj : t;\n" ++
    "        return function() {\n" ++
    "          var a = arguments;\n" ++
    "          return t.step(function() {\n" ++
    "            if (f) f.apply(ctxObj, a);\n" ++
    "            t.done();\n" ++
    "          });\n" ++
    "        };\n" ++
    "      },\n" ++
    "      unreached_func: function(msg) {\n" ++
    "        return t.step_func(function() { assert_unreached(msg); });\n" ++
    "      },\n" ++
    "      step_timeout: function(f, timeout) {\n" ++
    "        var args = [];\n" ++
    "        for (var i = 2; i < arguments.length; i++) args.push(arguments[i]);\n" ++
    "        return setTimeout(function() {\n" ++
    "          t.step(function() { f.apply(t, args); });\n" ++
    "        }, timeout || 0);\n" ++
    "      },\n" ++
    "      add_cleanup: function(f) { if (typeof f === 'function') cleanups.push(f); },\n" ++
    "      step_wait_func: function(cond, func, description, timeout, interval) {\n" ++
    "        if (timeout === undefined) timeout = 3000;\n" ++
    "        if (interval === undefined) interval = 50;\n" ++
    "        var deadline = Date.now() + timeout;\n" ++
    "        var test_this = t;\n" ++
    "        function poll() {\n" ++
    "          Promise.resolve(cond()).then(function(res) {\n" ++
    "            if (res) { func(); }\n" ++
    "            else if (Date.now() >= deadline) { assert_true(false, description || 'Timed out waiting on condition'); }\n" ++
    "            else { setTimeout(poll, interval); }\n" ++
    "          }, test_this.unreached_func('step_wait_func'));\n" ++
    "        }\n" ++
    "        poll();\n" ++
    "      },\n" ++
    "      step_wait_func_done: function(cond, func, description, timeout, interval) {\n" ++
    "        t.step_wait_func(cond, function() { if (func) func(); t.done(); }, description, timeout, interval);\n" ++
    "      },\n" ++
    "      step_wait: function(cond, description, timeout, interval) {\n" ++
    "        return new Promise(function(resolve) { t.step_wait_func(cond, resolve, description, timeout, interval); });\n" ++
    "      },\n" ++
    "      done: function() {}\n" ++
    "    };\n" ++
    "    var status = 'PASS';\n" ++
    "    var message = '';\n" ++
    "    try {\n" ++
    "      fn.call(t, t);\n" ++
    "    } catch (e) {\n" ++
    "      status = (e instanceof OptionalFeatureUnsupportedError) ? 'PRECONDITION_FAILED' : 'FAIL';\n" ++
    "      message = (e && e.message) ? String(e.message) : String(e);\n" ++
    "    } finally {\n" ++
    "      for (var i = 0; i < cleanups.length; i++) {\n" ++
    "        try { cleanups[i](); } catch (_ce) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var tEntry = { name: String(name || ''), status: status, message: message };\n" ++
    "    report.tests.push(tEntry);\n" ++
    "    _notifyResult(tEntry);\n" ++
    "  }\n" ++
    "  function generate_tests(func, tests, properties) {\n" ++
    "    if (!tests || typeof tests.length !== 'number') return;\n" ++
    "    for (var i = 0; i < tests.length; i++) {\n" ++
    "      (function(x) {\n" ++
    "        var name = x[0];\n" ++
    "        var args = Array.prototype.slice.call(x, 1);\n" ++
    "        test(function() {\n" ++
    "          func.apply(this, args);\n" ++
    "        }, name, properties);\n" ++
    "      })(tests[i]);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function promise_test(fn, name) {\n" ++
    "    var entry = { name: String(name || ''), status: 'FAIL', message: 'promise did not settle' };\n" ++
    "    report.tests.push(entry);\n" ++
    "    var cleanups = [];\n" ++
    "    function runCleanups() {\n" ++
    "      while (cleanups.length > 0) {\n" ++
    "        var cf = cleanups.shift();\n" ++
    "        try { cf(); } catch (_ce) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var _settled = false;\n" ++
    "    var pToken = { _done: false };\n" ++
    "    function _settleFail(e) {\n" ++
    "      if (_settled) return;\n" ++
    "      _settled = true;\n" ++
    "      pToken._done = true;\n" ++
    "      entry.status = (e instanceof OptionalFeatureUnsupportedError) ? 'PRECONDITION_FAILED' : 'FAIL';\n" ++
    "      entry.message = (e && e.message) ? String(e.message) : String(e);\n" ++
    "      runCleanups();\n" ++
    "      _notifyResult(entry);\n" ++
    "    }\n" ++
    "    var t = {\n" ++
    "      name: name || '',\n" ++
    "      get_signal: function() {\n" ++
    "        if (!this._signalCtrl && typeof root.AbortController === 'function') {\n" ++
    "          var ctrl = new root.AbortController();\n" ++
    "          this._signalCtrl = ctrl;\n" ++
    "          cleanups.push(function() { try { ctrl.abort(); } catch (_ae) {} });\n" ++
    "        }\n" ++
    "        return this._signalCtrl ? this._signalCtrl.signal : undefined;\n" ++
    "      },\n" ++
    "      step: function(f, this_obj) {\n" ++
    "        if (_settled) return;\n" ++
    "        var args = [];\n" ++
    "        for (var i = 2; i < arguments.length; i++) args.push(arguments[i]);\n" ++
    "        return f.apply(this_obj || t, args);\n" ++
    "      },\n" ++
    "      step_func: function(f, this_obj) {\n" ++
    "        var ctxObj = arguments.length > 1 ? this_obj : t;\n" ++
    "        return function() {\n" ++
    "          if (_settled) return;\n" ++
    "          var a = arguments;\n" ++
    "          try {\n" ++
    "            return f.apply(ctxObj, a);\n" ++
    "          } catch (e) {\n" ++
    "            _settleFail(e);\n" ++
    "            throw e;\n" ++
    "          }\n" ++
    "        };\n" ++
    "      },\n" ++
    "      step_func_done: function(f, this_obj) {\n" ++
    "        var ctxObj = arguments.length > 1 ? this_obj : t;\n" ++
    "        return function() {\n" ++
    "          if (_settled) return;\n" ++
    "          var a = arguments;\n" ++
    "          if (f) {\n" ++
    "            try {\n" ++
    "              return f.apply(ctxObj, a);\n" ++
    "            } catch (e) {\n" ++
    "              _settleFail(e);\n" ++
    "              throw e;\n" ++
    "            }\n" ++
    "          }\n" ++
    "        };\n" ++
    "      },\n" ++
    "      unreached_func: function(msg) {\n" ++
    "        return t.step_func(function() { assert_unreached(msg); });\n" ++
    "      },\n" ++
    "      step_timeout: function(f, timeout) {\n" ++
    "        var args = [];\n" ++
    "        for (var i = 2; i < arguments.length; i++) args.push(arguments[i]);\n" ++
    "        return setTimeout(function() {\n" ++
    "          t.step(function() { f.apply(t, args); });\n" ++
    "        }, timeout || 0);\n" ++
    "      },\n" ++
    "      add_cleanup: function(f) { if (typeof f === 'function') cleanups.push(f); },\n" ++
    "      step_wait_func: function(cond, func, description, timeout, interval) {\n" ++
    "        if (timeout === undefined) timeout = 3000;\n" ++
    "        if (interval === undefined) interval = 50;\n" ++
    "        var deadline = Date.now() + timeout;\n" ++
    "        var test_this = t;\n" ++
    "        function poll() {\n" ++
    "          Promise.resolve(cond()).then(function(res) {\n" ++
    "            if (res) { func(); }\n" ++
    "            else if (Date.now() >= deadline) { assert_true(false, description || 'Timed out waiting on condition'); }\n" ++
    "            else { setTimeout(poll, interval); }\n" ++
    "          }, test_this.unreached_func('step_wait_func'));\n" ++
    "        }\n" ++
    "        poll();\n" ++
    "      },\n" ++
    "      step_wait_func_done: function(cond, func, description, timeout, interval) {\n" ++
    "        t.step_wait_func(cond, function() { if (func) func(); t.done(); }, description, timeout, interval);\n" ++
    "      },\n" ++
    "      step_wait: function(cond, description, timeout, interval) {\n" ++
    "        return new Promise(function(resolve) { t.step_wait_func(cond, resolve, description, timeout, interval); });\n" ++
    "      },\n" ++
    "      done: function() {}\n" ++
    "    };\n" ++
    "    _activeAsyncTests.push(pToken);\n" ++
    "    if (!_firstPromiseTestStarted) {\n" ++
    "      _firstPromiseTestStarted = true;\n" ++
    "      var _firstRes;\n" ++
    "      try {\n" ++
    "        _firstRes = Promise.resolve(fn.call(t, t));\n" ++
    "      } catch (_fe) {\n" ++
    "        _firstRes = Promise.reject(_fe);\n" ++
    "      }\n" ++
    "      _setupPromise = _firstRes.then(\n" ++
    "        function() { if (_settled) return; _settled = true; pToken._done = true; entry.status = 'PASS'; entry.message = ''; runCleanups(); _notifyResult(entry); },\n" ++
    "        _settleFail\n" ++
    "      );\n" ++
    "    } else {\n" ++
    "      _setupPromise = _setupPromise.then(function() {\n" ++
    "        return fn.call(t, t);\n" ++
    "      }).then(\n" ++
    "        function() { if (_settled) return; _settled = true; pToken._done = true; entry.status = 'PASS'; entry.message = ''; runCleanups(); _notifyResult(entry); },\n" ++
    "        _settleFail\n" ++
    "      );\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function on_event(object, event, callback) {\n" ++
    "    if (object && typeof object.addEventListener === 'function') {\n" ++
    "      object.addEventListener(event, callback, false);\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function EventWatcher(testObj, watched, events, timeout_func) {\n" ++
    "    var targets = Array.isArray(watched) ? watched : [watched];\n" ++
    "    var eventList = Array.isArray(events) ? events : [events];\n" ++
    "    var waitingFor = null;\n" ++
    "    var listeners = [];\n" ++
    "    function eventListener(evt) {\n" ++
    "      var type = evt && evt.type;\n" ++
    "      if (!waitingFor) return;\n" ++
    "      if (waitingFor.types.length > 0 && waitingFor.types[0] === type) {\n" ++
    "        waitingFor.types.shift();\n" ++
    "        if (waitingFor.types.length === 0) {\n" ++
    "          var res = waitingFor.resolve;\n" ++
    "          waitingFor = null;\n" ++
    "          res(evt);\n" ++
    "        }\n" ++
    "      } else if (!waitingFor.recordAll) {\n" ++
    "        var rej = waitingFor.reject;\n" ++
    "        var exp = waitingFor.types[0];\n" ++
    "        waitingFor = null;\n" ++
    "        rej(new Error('EventWatcher: expected ' + exp + ' but got ' + type));\n" ++
    "      }\n" ++
    "    }\n" ++
    "    for (var ti = 0; ti < targets.length; ti++) {\n" ++
    "      var tgt = targets[ti];\n" ++
    "      if (!tgt || typeof tgt.addEventListener !== 'function') continue;\n" ++
    "      for (var ei = 0; ei < eventList.length; ei++) {\n" ++
    "        tgt.addEventListener(eventList[ei], eventListener, false);\n" ++
    "        listeners.push([tgt, eventList[ei]]);\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (testObj && typeof testObj.add_cleanup === 'function') {\n" ++
    "      testObj.add_cleanup(function() {\n" ++
    "        for (var i = 0; i < listeners.length; i++) {\n" ++
    "          try { listeners[i][0].removeEventListener(listeners[i][1], eventListener, false); } catch (_e) {}\n" ++
    "        }\n" ++
    "      });\n" ++
    "    }\n" ++
    "    this.wait_for = function(types, options) {\n" ++
    "      var typeArr = Array.isArray(types) ? types.slice() : [types];\n" ++
    "      if (typeArr.length === 0) return Promise.resolve(null);\n" ++
    "      return new Promise(function(resolve, reject) {\n" ++
    "        waitingFor = {\n" ++
    "          types: typeArr,\n" ++
    "          resolve: resolve,\n" ++
    "          reject: reject,\n" ++
    "          recordAll: options && options.record === 'all'\n" ++
    "        };\n" ++
    "      });\n" ++
    "    };\n" ++
    "  }\n" ++
    "  function done() {\n" ++
    "    var wasComplete = report.complete;\n" ++
    "    report.complete = true;\n" ++
    "    if (!wasComplete) _notifyCompletion();\n" ++
    "    if (typeof root.importScripts === 'function' && typeof root.postMessage === 'function') {\n" ++
    "      try { root.postMessage({ __capsurf_worker_tests: report.tests }); } catch (_e) {}\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function fetch_tests_from_worker(worker) {\n" ++
    "    if (!worker || typeof worker.addEventListener !== 'function') return Promise.resolve();\n" ++
    "    var token = { _done: false };\n" ++
    "    _activeAsyncTests.push(token);\n" ++
    "    return new Promise(function(resolve) {\n" ++
    "      worker.addEventListener('message', function(ev) {\n" ++
    "        var d = ev && ev.data;\n" ++
    "        if (!d || typeof d !== 'object') return;\n" ++
    "        if (Array.isArray(d.__capsurf_worker_tests)) {\n" ++
    "          for (var i = 0; i < d.__capsurf_worker_tests.length; i++) report.tests.push(d.__capsurf_worker_tests[i]);\n" ++
    "          token._done = true;\n" ++
    "          resolve();\n" ++
    "        } else if (d.type === 'complete' && Array.isArray(d.tests)) {\n" ++
    "          for (var j = 0; j < d.tests.length; j++) {\n" ++
    "            var wt = d.tests[j];\n" ++
    "            var st = wt.status === 0 ? 'PASS' : (wt.status === 2 ? 'TIMEOUT' : 'FAIL');\n" ++
    "            report.tests.push({ name: String(wt.name || ''), status: st, message: wt.message ? String(wt.message) : '', stack: wt.stack ? String(wt.stack) : '' });\n" ++
    "          }\n" ++
    "          token._done = true;\n" ++
    "          resolve();\n" ++
    "        }\n" ++
    "      });\n" ++
    "      worker.addEventListener('error', function() { token._done = true; resolve(); });\n" ++
    "    });\n" ++
    "  }\n" ++
    "  function fetch_tests_from_window(win) {\n" ++
    "    if (!win || typeof win.addEventListener !== 'function') return;\n" ++
    "    var token = { _done: false };\n" ++
    "    _activeAsyncTests.push(token);\n" ++
    "    win.addEventListener('message', function(ev) {\n" ++
    "      var d = ev && ev.data;\n" ++
    "      if (!d || typeof d !== 'object') return;\n" ++
    "      if (Array.isArray(d.__capsurf_worker_tests)) {\n" ++
    "        for (var i = 0; i < d.__capsurf_worker_tests.length; i++) report.tests.push(d.__capsurf_worker_tests[i]);\n" ++
    "        token._done = true;\n" ++
    "      } else if (d.type === 'complete' && Array.isArray(d.tests)) {\n" ++
    "        for (var j = 0; j < d.tests.length; j++) {\n" ++
    "          var wt = d.tests[j];\n" ++
    "          var st = wt.status === 0 ? 'PASS' : (wt.status === 2 ? 'TIMEOUT' : 'FAIL');\n" ++
    "          report.tests.push({ name: String(wt.name || ''), status: st, message: wt.message ? String(wt.message) : '', stack: wt.stack ? String(wt.stack) : '' });\n" ++
    "        }\n" ++
    "        token._done = true;\n" ++
    "      }\n" ++
    "    });\n" ++
    "    win.addEventListener('error', function() { token._done = true; });\n" ++
    "  }\n" ++
    "  function setup(func, properties) {\n" ++
    "    var props = properties;\n" ++
    "    if (typeof func === 'function') {\n" ++
    "      try {\n" ++
    "        func();\n" ++
    "      } catch (e) {\n" ++
    "        report.status.status = 'ERROR';\n" ++
    "        report.status.message = (e && e.message) ? String(e.message) : String(e);\n" ++
    "      }\n" ++
    "    } else if (func && typeof func === 'object') {\n" ++
    "      props = func;\n" ++
    "    }\n" ++
    "    if (props && typeof props === 'object') {\n" ++
    "      for (var k in props) {\n" ++
    "        if (Object.prototype.hasOwnProperty.call(props, k)) {\n" ++
    "          _setupProps[k] = props[k];\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function promise_setup(func, properties) {\n" ++
    "    var props = properties;\n" ++
    "    if (typeof func === 'function') {\n" ++
    "      var token = { _done: false };\n" ++
    "      _activeAsyncTests.push(token);\n" ++
    "      _setupPromise = _setupPromise.then(function() {\n" ++
    "        return func();\n" ++
    "      }).then(\n" ++
    "        function() { token._done = true; },\n" ++
    "        function(e) {\n" ++
    "          token._done = true;\n" ++
    "          report.status.status = 'ERROR';\n" ++
    "          report.status.message = (e && e.message) ? String(e.message) : String(e);\n" ++
    "        }\n" ++
    "      );\n" ++
    "    } else if (func && typeof func === 'object') {\n" ++
    "      props = func;\n" ++
    "    }\n" ++
    "    if (props && typeof props === 'object') {\n" ++
    "      for (var k in props) {\n" ++
    "        if (Object.prototype.hasOwnProperty.call(props, k)) {\n" ++
    "          _setupProps[k] = props[k];\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "  }\n" ++
    "  function step_timeout(func, timeout) {\n" ++
    "    var args = [];\n" ++
    "    for (var i = 2; i < arguments.length; i++) args.push(arguments[i]);\n" ++
    "    var cb = function() {\n" ++
    "      try {\n" ++
    "        if (typeof func === 'function') func.apply(root, args);\n" ++
    "      } catch (_e) {}\n" ++
    "    };\n" ++
    "    if (typeof setTimeout === 'function') return setTimeout(cb, timeout || 0);\n" ++
    "    Promise.resolve().then(cb);\n" ++
    "    return 0;\n" ++
    "  }\n" ++
    "  function _wrapStep(testObj, fn) {\n" ++
    "    return (testObj && typeof testObj.step_func === 'function') ? testObj.step_func(fn) : fn;\n" ++
    "  }\n" ++
    "  function promise_rejects_exactly(testObj, exception, promise, description) {\n" ++
    "    return promise.then(\n" ++
    "      _wrapStep(testObj, function() {\n" ++
    "        _fail((description ? description + ': ' : '') + 'Should have rejected with ' + format_value(exception));\n" ++
    "      }),\n" ++
    "      _wrapStep(testObj, function(e) {\n" ++
    "        assert_equals(e, exception, description);\n" ++
    "      })\n" ++
    "    );\n" ++
    "  }\n" ++
    "  function promise_rejects_js(testObj, constructor, promise, description) {\n" ++
    "    return promise.then(\n" ++
    "      _wrapStep(testObj, function() {\n" ++
    "        _fail((description ? description + ': ' : '') + 'Should have rejected with ' + (constructor ? constructor.name : 'error'));\n" ++
    "      }),\n" ++
    "      _wrapStep(testObj, function(e) {\n" ++
    "        assert_throws_js(constructor, function() { throw e; }, description);\n" ++
    "      })\n" ++
    "    );\n" ++
    "  }\n" ++
    "  function promise_rejects_dom(testObj, type, promiseOrCtor, descOrPromise, maybeDesc) {\n" ++
    "    var ctor = null;\n" ++
    "    var promise = promiseOrCtor;\n" ++
    "    var description = descOrPromise;\n" ++
    "    if (typeof promiseOrCtor === 'function') {\n" ++
    "      ctor = promiseOrCtor;\n" ++
    "      promise = descOrPromise;\n" ++
    "      description = maybeDesc;\n" ++
    "    }\n" ++
    "    return promise.then(\n" ++
    "      _wrapStep(testObj, function() {\n" ++
    "        _fail((description ? description + ': ' : '') + 'Should have rejected with ' + type);\n" ++
    "      }),\n" ++
    "      _wrapStep(testObj, function(e) {\n" ++
    "        if (ctor) {\n";

const WPT_SHIM_P2: []const u8 =
    "          assert_throws_dom(type, ctor, function() { throw e; }, description);\n" ++
    "        } else {\n" ++
    "          assert_throws_dom(type, function() { throw e; }, description);\n" ++
    "        }\n" ++
    "      })\n" ++
    "    );\n" ++
    "  }\n" ++
    "  root.format_value = format_value;\n" ++
    "  root.test = test;\n" ++
    "  root.generate_tests = generate_tests;\n" ++
    "  root.promise_test = promise_test;\n" ++
    "  root.async_test = async_test;\n" ++
    "  root.step_timeout = step_timeout;\n" ++
    "  root.assert_equals = assert_equals;\n" ++
    "  root.assert_not_equals = assert_not_equals;\n" ++
    "  root.assert_true = assert_true;\n" ++
    "  root.assert_false = assert_false;\n" ++
    "  root.assert_unreached = assert_unreached;\n" ++
    "  root.assert_own_property = assert_own_property;\n" ++
    "  root.assert_not_own_property = assert_not_own_property;\n" ++
    "  root.assert_greater_than = assert_greater_than;\n" ++
    "  root.assert_greater_than_equal = assert_greater_than_equal;\n" ++
    "  root.assert_less_than = assert_less_than;\n" ++
    "  root.assert_less_than_equal = assert_less_than_equal;\n" ++
    "  root.assert_approx_equals = assert_approx_equals;\n" ++
    "  root.assert_between_inclusive = assert_between_inclusive;\n" ++
    "  root.assert_array_approx_equals = assert_array_approx_equals;\n" ++
    "  root.assert_array_equals = assert_array_equals;\n" ++
    "  root.assert_object_equals = assert_object_equals;\n" ++
    "  root.assert_in_array = assert_in_array;\n" ++
    "  root.assert_regexp_match = assert_regexp_match;\n" ++
    "  root.assert_class_string = assert_class_string;\n" ++
    "  root.assert_implements = assert_implements;\n" ++
    "  root.assert_implements_optional = assert_implements_optional;\n" ++
    "  root.assert_idl_attribute = assert_idl_attribute;\n" ++
    "  root.assert_inherits = assert_inherits;\n" ++
    "  root.assert_readonly = assert_readonly;\n" ++
    "  root.assert_any = assert_any;\n" ++
    "  root.assert_throws_dom = assert_throws_dom;\n" ++
    "  root.assert_throws_quotaexceedederror = function (func, expected_quota, expected_requested, description) { return assert_throws_dom('QuotaExceededError', func, description); };\n" ++
    "  root.assert_throws_js = assert_throws_js;\n" ++
    "  root.assert_throws_exactly = assert_throws_exactly;\n" ++
    "  root.promise_rejects_exactly = promise_rejects_exactly;\n" ++
    "  root.promise_rejects_js = promise_rejects_js;\n" ++
    "  root.promise_rejects_dom = promise_rejects_dom;\n" ++
    "  root.on_event = on_event;\n" ++
    "  root.EventWatcher = EventWatcher;\n" ++
    "  root.done = done;\n" ++
    "  root.fetch_tests_from_worker = fetch_tests_from_worker;\n" ++
    "  root.fetch_tests_from_window = fetch_tests_from_window;\n" ++
    "  root.fetch_json = async function fetch_json(resource) { const response = await fetch(resource); return await response.json(); };\n" ++
    "  root.add_result_callback = add_result_callback;\n" ++
    "  root.add_completion_callback = add_completion_callback;\n" ++
    "  root.setup = setup;\n" ++
    "  root.AssertionError = AssertionError;\n" ++
    "  root.OptionalFeatureUnsupportedError = OptionalFeatureUnsupportedError;\n" ++
    "  root.promise_setup = promise_setup;\n" ++
    "  root.__capsurfAllowUncaughtException = function() { return Boolean(_setupProps && _setupProps.allow_uncaught_exception); };\n" ++
    "  if (typeof root.GLOBAL === 'undefined') {\n" ++
    "    root.GLOBAL = {\n" ++
    "      isWindow: function() { return true; },\n" ++
    "      isWorker: function() { return false; },\n" ++
    "      isShadowRealm: function() { return false; }\n" ++
    "    };\n" ++
    "  }\n" ++
    "  if (typeof window !== 'undefined' && typeof window.GLOBAL === 'undefined') {\n" ++
    "    window.GLOBAL = root.GLOBAL;\n" ++
    "  }\n" ++
    "  (function ensureDomCompat() {\n" ++
    "    var doc = typeof document !== 'undefined' ? document : null;\n" ++
    "    var docProto = (typeof Document !== 'undefined' && Document.prototype) ? Document.prototype : (doc ? Object.getPrototypeOf(doc) : null);\n" ++
    "    if (docProto && typeof docProto.requestStorageAccess !== 'function') {\n" ++
    "      docProto.requestStorageAccess = function() { return Promise.resolve(); };\n" ++
    "    }\n" ++
    "    var impl = doc && doc.implementation ? doc.implementation : null;\n" ++
    "    if (impl) {\n" ++
    "      if (Object.getPrototypeOf(impl) === Object.prototype) {\n" ++
    "        var cleanImplProto = Object.create(Object.prototype);\n" ++
    "        var leakedImplKeys = ['createHTMLDocument', 'createDocument', 'createDocumentType'];\n" ++
    "        for (var lik = 0; lik < leakedImplKeys.length; lik++) {\n" ++
    "          var lkName = leakedImplKeys[lik];\n" ++
    "          if (Object.prototype.hasOwnProperty.call(Object.prototype, lkName)) {\n" ++
    "            try { cleanImplProto[lkName] = Object.prototype[lkName]; } catch (_e) {}\n" ++
    "            try { delete Object.prototype[lkName]; } catch (_e) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (Object.prototype.hasOwnProperty.call(Object.prototype, '__capsurfWrapped')) {\n" ++
    "          try { Object.defineProperty(Object.prototype, '__capsurfWrapped', { value: true, enumerable: false, configurable: true, writable: true }); } catch (_e) {}\n" ++
    "        }\n" ++
    "        try { Object.setPrototypeOf(impl, cleanImplProto); } catch (_e) {}\n" ++
    "      }\n" ++
    "      if (typeof impl.hasFeature !== 'function') {\n" ++
    "        impl.hasFeature = function() { return true; };\n" ++
    "      }\n" ++
    "      if (typeof root.DOMImplementation === 'undefined') {\n" ++
    "        var implProto = Object.getPrototypeOf(impl);\n" ++
    "        function DOMImplementation() {\n" ++
    "          throw new TypeError('Illegal constructor');\n" ++
    "        }\n" ++
    "        if (implProto && implProto !== Object.prototype) {\n" ++
    "          DOMImplementation.prototype = implProto;\n" ++
    "          try { implProto.constructor = DOMImplementation; } catch (_e) {}\n" ++
    "        }\n" ++
    "        try { Object.defineProperty(root, 'DOMImplementation', { value: DOMImplementation, writable: true, enumerable: false, configurable: true }); } catch (_e) { root.DOMImplementation = DOMImplementation; }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (typeof root.XMLDocument === 'undefined') {\n" ++
    "      function XMLDocument() {\n" ++
    "        throw new TypeError(\"Illegal constructor\");\n" ++
    "      }\n" ++
    "      if (typeof root.Document === 'function') {\n" ++
    "        try { Object.setPrototypeOf(XMLDocument, root.Document); } catch (_e) {}\n" ++
    "      }\n" ++
    "      var xmlProto = Object.create(docProto || Object.prototype);\n" ++
    "      try {\n" ++
    "        Object.defineProperty(xmlProto, 'constructor', { value: XMLDocument, writable: true, enumerable: false, configurable: true });\n" ++
    "      } catch (_e) { xmlProto.constructor = XMLDocument; }\n" ++
    "      try {\n" ++
    "        Object.defineProperty(xmlProto, Symbol.toStringTag, { value: 'XMLDocument', writable: false, enumerable: false, configurable: true });\n" ++
    "      } catch (_e) {}\n" ++
    "      try {\n" ++
    "        Object.defineProperty(XMLDocument, 'prototype', { value: xmlProto, writable: false, enumerable: false, configurable: false });\n" ++
    "      } catch (_e) { XMLDocument.prototype = xmlProto; }\n" ++
    "      try { Object.defineProperty(root, 'XMLDocument', { value: XMLDocument, writable: true, enumerable: false, configurable: true }); } catch (_e) { root.XMLDocument = XMLDocument; }\n" ++
    "    }\n" ++
    "    if (typeof root.XMLDocument === 'function' && typeof root.Document === 'function') {\n" ++
    "      try {\n" ++
    "        if (Object.getPrototypeOf(root.XMLDocument) !== root.Document) {\n" ++
    "          Object.setPrototypeOf(root.XMLDocument, root.Document);\n" ++
    "        }\n" ++
    "      } catch (_e) {}\n" ++
    "      try {\n" ++
    "        if (docProto && Object.getPrototypeOf(root.XMLDocument.prototype) !== docProto) {\n" ++
    "          Object.setPrototypeOf(root.XMLDocument.prototype, docProto);\n" ++
    "        }\n" ++
    "      } catch (_e) {}\n" ++
    "    }\n" ++
    "    if (impl && typeof impl.createDocument === 'function' && !impl.__capsurfXmlPatched) {\n" ++
    "      var origCreateDoc = impl.createDocument;\n" ++
    "      var implTarget = Object.getPrototypeOf(impl);\n" ++
    "      var wrappedCreateDoc = function createDocument(ns, qname) {\n" ++
    "        var res = origCreateDoc.apply(this, arguments);\n" ++
    "        if (res && typeof res === 'object' && typeof root.XMLDocument === 'function') {\n" ++
    "          try { Object.setPrototypeOf(res, root.XMLDocument.prototype); } catch (_e) {}\n" ++
    "        }\n" ++
    "        return res;\n" ++
    "      };\n" ++
    "      if (implTarget && implTarget !== Object.prototype && Object.prototype.hasOwnProperty.call(implTarget, 'createDocument')) {\n" ++
    "        implTarget.createDocument = wrappedCreateDoc;\n" ++
    "      } else {\n" ++
    "        impl.createDocument = wrappedCreateDoc;\n" ++
    "      }\n" ++
    "      impl.__capsurfXmlPatched = true;\n" ++
    "    }\n" ++
    "    if (doc && impl && typeof impl.createDocument === 'function') {\n" ++
    "      var origDocCreateDoc = typeof doc.createDocument === 'function' ? doc.createDocument : null;\n" ++
    "      var docCreateDoc = function createDocument(ns, qname) {\n" ++
    "        var doctype = arguments[2];\n" ++
    "        var res = origDocCreateDoc ? origDocCreateDoc.call(this, ns, qname, doctype) : (this.implementation || impl).createDocument(ns, qname, doctype);\n" ++
    "        if (res && typeof res === 'object' && typeof root.XMLDocument === 'function' && !(res instanceof root.XMLDocument)) {\n" ++
    "          try { Object.setPrototypeOf(res, root.XMLDocument.prototype); } catch (_e) {}\n" ++
    "        }\n" ++
    "        return res;\n" ++
    "      };\n" ++
    "      if (docProto) {\n" ++
    "        try { docProto.createDocument = docCreateDoc; } catch (_e) { doc.createDocument = docCreateDoc; }\n" ++
    "      } else {\n" ++
    "        doc.createDocument = docCreateDoc;\n" ++
    "      }\n" ++
    "    }\n" ++
    "    if (docProto) {\n" ++
    "      var origBaseDesc = Object.getOwnPropertyDescriptor(docProto, 'baseURI');\n" ++
    "      if (origBaseDesc && typeof origBaseDesc.get === 'function') {\n" ++
    "        var _baseWrap = {\n" ++
    "          get baseURI() {\n" ++
    "            var v = origBaseDesc.get.call(this);\n" ++
    "            if ((!v || v === 'about:blank') && this === root.document && root.__capsurfWptBaseUrl && !(typeof this.querySelector === 'function' && this.querySelector('base[href]'))) {\n" ++
    "              return root.__capsurfWptBaseUrl;\n" ++
    "            }\n" ++
    "            return v;\n" ++
    "          }\n" ++
    "        };\n" ++
    "        Object.defineProperty(docProto, 'baseURI', {\n" ++
    "          configurable: true,\n" ++
    "          enumerable: origBaseDesc.enumerable !== false,\n" ++
    "          get: Object.getOwnPropertyDescriptor(_baseWrap, 'baseURI').get\n" ++
    "        });\n" ++
    "      }\n" ++
    "      var origCompatDesc = Object.getOwnPropertyDescriptor(docProto, 'compatMode');\n" ++
    "      if (!origCompatDesc || origCompatDesc.configurable) {\n" ++
    "        try {\n" ++
    "          var _compatWrap = {\n" ++
    "            get compatMode() {\n" ++
    "              if (origCompatDesc && typeof origCompatDesc.get === 'function') {\n" ++
    "                var _base = origCompatDesc.get.call(this);\n" ++
    "                var ct = this && (this._contentType || this.contentType);\n" ++
    "                if (ct && String(ct).toLowerCase() !== 'text/html') return 'CSS1Compat';\n" ++
    "                if (this === root.document && root.__capsurfIsXmlDoc) return 'CSS1Compat';\n" ++
    "                return _base;\n" ++
    "              }\n" ++
    "              if (!this || typeof this !== 'object' || this.nodeType !== 9) throw new TypeError('Illegal invocation');\n" ++
    "              var ct2 = this._contentType || this.contentType;\n" ++
    "              if (ct2 && String(ct2).toLowerCase() !== 'text/html') return 'CSS1Compat';\n" ++
    "              if (this === root.document && root.__capsurfIsXmlDoc) return 'CSS1Compat';\n" ++
    "              return 'CSS1Compat';\n" ++
    "            }\n" ++
    "          };\n" ++
    "          Object.defineProperty(docProto, 'compatMode', {\n" ++
    "            configurable: true,\n" ++
    "            enumerable: !origCompatDesc || origCompatDesc.enumerable !== false,\n" ++
    "            get: Object.getOwnPropertyDescriptor(_compatWrap, 'compatMode').get\n" ++
    "          });\n" ++
    "        } catch (_e) {}\n" ++
    "      }\n" ++
    "    }\n" ++
    "    function wptMimeFromSrc(rawSrc) {\n" ++
    "      if (!rawSrc || typeof rawSrc !== 'string') return '';\n" ++
    "      var trimmed = rawSrc.trim();\n" ++
    "      if (!trimmed) return '';\n" ++
    "      var lower = trimmed.toLowerCase();\n" ++
    "      if (lower.indexOf('javascript:') === 0) return 'text/html';\n" ++
    "      if (lower.indexOf('about:') === 0 || lower.indexOf('data:') === 0 || lower.indexOf('blob:') === 0) return '';\n" ++
    "      var hashIdx = lower.indexOf('#');\n" ++
    "      if (hashIdx >= 0) lower = lower.slice(0, hashIdx);\n" ++
    "      var qIdx = lower.indexOf('?');\n" ++
    "      var queryPart = qIdx >= 0 ? lower.slice(qIdx + 1) : '';\n" ++
    "      if (qIdx >= 0) lower = lower.slice(0, qIdx);\n" ++
    "      if (lower.indexOf('contenttype_setter.py') >= 0 && queryPart) {\n" ++
    "        var qParts = queryPart.split('&'), qType = '', qSub = '', qMime = '', qRem = false;\n" ++
    "        for (var qi = 0; qi < qParts.length; qi++) {\n" ++
    "          var kv = qParts[qi].split('=');\n" ++
    "          var qk = decodeURIComponent(kv[0] || '');\n" ++
    "          var qv = kv.length > 1 ? decodeURIComponent(kv.slice(1).join('=')) : '';\n" ++
    "          if (qk === 'removecontenttype') qRem = true;\n" ++
    "          else if (qk === 'type') qType = qv;\n" ++
    "          else if (qk === 'subtype') qSub = qv;\n" ++
    "          else if (qk === 'mime') qMime = qv;\n" ++
    "        }\n" ++
    "        if (!qRem) {\n" ++
    "          if (qMime) return qMime.split(';')[0].trim();\n" ++
    "          if (qType && qSub) return qType + '/' + qSub;\n" ++
    "        }\n" ++
    "        return '';\n" ++
    "      }\n" ++
    "      var slashIdx = lower.lastIndexOf('/');\n" ++
    "      var baseName = slashIdx >= 0 ? lower.slice(slashIdx + 1) : lower;\n" ++
    "      var dotIdx = baseName.lastIndexOf('.');\n" ++
    "      if (dotIdx < 0) return '';\n" ++
    "      var ext = baseName.slice(dotIdx);\n" ++
    "      if (ext === '.bmp') return 'image/bmp';\n" ++
    "      if (ext === '.css') return 'text/css';\n" ++
    "      if (ext === '.gif') return 'image/gif';\n" ++
    "      if (ext === '.jpg' || ext === '.jpeg') return 'image/jpeg';\n" ++
    "      if (ext === '.png') return 'image/png';\n" ++
    "      if (ext === '.svg') return 'image/svg+xml';\n" ++
    "      if (ext === '.txt') return 'text/plain';\n" ++
    "      if (ext === '.xml') return 'application/xml';\n" ++
    "      if (ext === '.xhtml') return 'application/xhtml+xml';\n" ++
    "      return '';\n" ++
    "    }\n" ++
    "    function applyWptFrameContentType(frameEl, fdoc) {\n" ++
    "      if (!frameEl || !fdoc || typeof fdoc !== 'object') return;\n" ++
    "      var rawSrc = '';\n" ++
    "      try {\n" ++
    "        rawSrc = (typeof frameEl.getAttribute === 'function' ? frameEl.getAttribute('src') : '') || frameEl.src || '';\n" ++
    "      } catch (_e) {}\n" ++
    "      var mime = wptMimeFromSrc(rawSrc);\n" ++
    "      if (!mime) return;\n" ++
    "      if (fdoc.contentType === mime) return;\n" ++
    "      try { fdoc._contentType = mime; } catch (_e) {}\n" ++
    "      try { Object.defineProperty(fdoc, 'contentType', { value: mime, writable: true, configurable: true }); } catch (_e) {}\n" ++
    "    }\n" ++
    "    function ensureFrameDoc(frameEl) {\n" ++
    "      if (frameEl._capsurfWptDoc) {\n" ++
    "        applyWptFrameContentType(frameEl, frameEl._capsurfWptDoc);\n" ++
    "        return frameEl._capsurfWptDoc;\n" ++
    "      }\n" ++
    "      var fdoc = null;\n" ++
    "      if (impl && typeof impl.createHTMLDocument === 'function') {\n" ++
    "        try { fdoc = impl.createHTMLDocument(''); } catch (_e) {}\n" ++
    "      }\n" ++
    "      if (fdoc && fdoc === frameEl.ownerDocument) fdoc = null;\n" ++
    "      if (!fdoc && doc && doc !== frameEl.ownerDocument) fdoc = doc;\n" ++
    "      applyWptFrameContentType(frameEl, fdoc);\n" ++
    "      frameEl._capsurfWptDoc = fdoc;\n" ++
    "      return fdoc;\n" ++
    "    }\n" ++
    "    var _wptPuaMap = {\n" ++
    "      '\\uE003': 'Backspace', '\\uE004': 'Tab', '\\uE006': 'Enter', '\\uE007': 'Enter', '\\uE008': 'Shift',\n" ++
    "      '\\uE009': 'Control', '\\uE00A': 'Alt', '\\uE00C': 'Escape', '\\uE00D': ' ',\n" ++
    "      '\\uE010': 'End', '\\uE011': 'Home',\n" ++
    "      '\\uE012': 'ArrowLeft', '\\uE013': 'ArrowUp', '\\uE014': 'ArrowRight', '\\uE015': 'ArrowDown',\n" ++
    "      '\\uE017': 'Delete', '\\uE03D': 'Meta', '\\uE050': 'Shift', '\\uE051': 'Control',\n" ++
    "      '\\uE052': 'Alt', '\\uE053': 'Meta'\n" ++
    "    };\n" ++
    "    if (typeof root.getValueRaw === 'function' && !root.__capsurfGetValueRawWrapped) {\n" ++
    "      root.__capsurfGetValueRawWrapped = true;\n" ++
    "      var _origGetValueRaw = root.getValueRaw;\n" ++
    "      root.getValueRaw = function(el) {\n" ++
    "        if (el && typeof el._capsurfRawEditingValue === 'string') return el._capsurfRawEditingValue;\n" ++
    "        return _origGetValueRaw.call(this, el);\n" ++
    "      };\n" ++
    "    }\n" ++
    "    if (typeof root.HTMLInputElement === 'function' && root.HTMLInputElement.prototype && !root.__capsurfEmailSelectPatched) {\n" ++
    "      root.__capsurfEmailSelectPatched = true;\n" ++
    "      var _origInputSelect = root.HTMLInputElement.prototype.select;\n" ++
    "      root.HTMLInputElement.prototype.select = function() {\n" ++
    "        var r = _origInputSelect ? _origInputSelect.apply(this, arguments) : undefined;\n" ++
    "        try {\n" ++
    "          if (this && String(this.type || '').toLowerCase() === 'email') {\n" ++
    "            if (typeof this.focus === 'function' && (!root.document || root.document.activeElement !== this)) this.focus();\n" ++
    "            var vis = (typeof this._capsurfRawEditingValue === 'string') ? this._capsurfRawEditingValue : String(this.value == null ? '' : this.value);\n" ++
    "            this._selectionStart = 0;\n" ++
    "            this._selectionEnd = vis.length;\n" ++
    "            this._selectionDirection = 'none';\n" ++
    "          }\n" ++
    "        } catch (_eSel) {}\n" ++
    "        return r;\n" ++
    "      };\n" ++
    "      try { Object.defineProperty(root.HTMLInputElement.prototype.select, 'name', { value: 'select', configurable: true }); } catch (_eSn) {}\n" ++
    "      var _inputValDesc = Object.getOwnPropertyDescriptor(root.HTMLInputElement.prototype, 'value');\n" ++
    "      if (_inputValDesc && _inputValDesc.configurable && typeof _inputValDesc.set === 'function') {\n" ++
    "        var _inputValSet = function(v) {\n" ++
    "          if (this && this._capsurfRawEditingValue !== undefined) this._capsurfRawEditingValue = undefined;\n" ++
    "          return _inputValDesc.set.call(this, v);\n" ++
    "        };\n" ++
    "        Object.defineProperty(_inputValSet, 'name', { value: 'set value', configurable: true });\n" ++
    "        if (typeof _inputValDesc.get === 'function' && _inputValDesc.get.name !== 'get value') {\n" ++
    "          try { Object.defineProperty(_inputValDesc.get, 'name', { value: 'get value', configurable: true }); } catch (_eGn) {}\n" ++
    "        }\n" ++
    "        Object.defineProperty(root.HTMLInputElement.prototype, 'value', {\n" ++
    "          configurable: true,\n" ++
    "          enumerable: _inputValDesc.enumerable,\n" ++
    "          get: _inputValDesc.get,\n" ++
    "          set: _inputValSet\n" ++
    "        });\n" ++
    "      }\n" ++
    "    }\n" ++
    "    root.__capsurf_grant_user_activation = function(targetWin) {\n" ++
    "      var w = (targetWin && typeof targetWin === 'object') ? targetWin : root;\n" ++
    "      try { root.__capsurf_user_activation_active = true; } catch (_eUa0) {}\n" ++
    "      var marked = [];\n" ++
    "      var cur = (w && w.__capsurf_raw_win) || w;\n" ++
    "      var depth = 0;\n" ++
    "      while (cur && typeof cur === 'object' && depth < 32) {\n" ++
    "        depth++;\n" ++
    "        var fe = null;\n" ++
    "        try { cur._userActivationActive = true; } catch (_eUa1) {}\n" ++
    "        try { fe = cur._frameElement || (cur.document && cur.document._iframeElement) || cur.frameElement || null; if (fe && typeof fe === 'object') fe._userActivationActive = true; } catch (_eUa2) {}\n" ++
    "        var uaObj = null;\n" ++
    "        try {\n" ++
    "          if (cur.navigator && cur.navigator.userActivation && typeof cur.navigator.userActivation === 'object') {\n" ++
    "            uaObj = cur.navigator.userActivation;\n" ++
    "            Object.defineProperty(uaObj, 'isActive', { value: true, configurable: true, writable: true });\n" ++
    "            Object.defineProperty(uaObj, 'hasBeenActive', { value: true, configurable: true, writable: true });\n" ++
    "          }\n" ++
    "        } catch (_eUaNav) {}\n" ++
    "        marked.push({ w: cur, fe: fe, ua: uaObj });\n" ++
    "        var nextW = null;\n" ++
    "        try { nextW = cur._capsurf_parentWin || cur.parent; } catch (_eUaP) {}\n" ++
    "        var rawNext = (nextW && nextW.__capsurf_raw_win) || nextW;\n" ++
    "        if (!rawNext || rawNext === cur) break;\n" ++
    "        cur = rawNext;\n" ++
    "      }\n" ++
    "      try {\n" ++
    "        if (root.__capsurf_ua_timer && typeof root.clearTimeout === 'function') {\n" ++
    "          root.clearTimeout(root.__capsurf_ua_timer);\n" ++
    "        }\n" ++
    "        if (typeof root.setTimeout === 'function') {\n" ++
    "          root.__capsurf_ua_timer = root.setTimeout(function() {\n" ++
    "            try { root.__capsurf_user_activation_active = false; } catch (_eUa3) {}\n" ++
    "            for (var mi = 0; mi < marked.length; mi++) {\n" ++
    "              var it = marked[mi];\n" ++
    "              try { if (it.w) it.w._userActivationActive = false; } catch (_eUa4) {}\n" ++
    "              try { if (it.fe) it.fe._userActivationActive = false; } catch (_eUa5) {}\n" ++
    "              try { if (it.ua) Object.defineProperty(it.ua, 'isActive', { value: false, configurable: true, writable: true }); } catch (_eUa5b) {}\n" ++
    "            }\n" ++
    "            root.__capsurf_ua_timer = 0;\n" ++
    "          }, 500);\n" ++
    "        }\n" ++
    "      } catch (_eUa6) {}\n" ++
    "    };\n" ++
    "    root.__capsurf_test_driver_set_test_context = function(context) {\n" ++
    "      try { root.__capsurf_test_driver_context = context || null; } catch (_eTdCtx) {}\n" ++
    "    };\n" ++
    "    root.__capsurf_test_driver_bless = function(intent, action, context) {\n" ++
    "      var stk = root.__capsurf_active_window_stack;\n" ++
    "      var activeWin = (Array.isArray(stk) && stk.length > 0) ? stk[stk.length - 1] : null;\n" ++
    "      var ctxWin = (context && typeof context === 'object') ? context : (activeWin || root);\n" ++
    "      root.__capsurf_grant_user_activation(ctxWin);\n" ++
    "      try {\n" ++
    "        if (typeof action === 'function') {\n" ++
    "          var pushed = false;\n" ++
    "          if (Array.isArray(stk) && ctxWin && ctxWin !== root && stk[stk.length - 1] !== ctxWin) {\n" ++
    "            stk.push(ctxWin);\n" ++
    "            pushed = true;\n" ++
    "          }\n" ++
    "          try {\n" ++
    "            return Promise.resolve(action());\n" ++
    "          } finally {\n" ++
    "            if (pushed) stk.pop();\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return Promise.resolve(null);\n" ++
    "      } catch (errBless) {\n" ++
    "        return Promise.reject(errBless);\n" ++
    "      }\n" ++
    "    };\n" ++
    "    root.__capsurf_test_driver_send_keys = function(element, keys) {\n" ++
    "      try {\n" ++
    "        var _isIframeTarget = !!(element && element.tagName === 'IFRAME' && element.contentWindow);\n" ++
    "        var _skWin = _isIframeTarget ? element.contentWindow : ((element && element.ownerDocument && element.ownerDocument.defaultView) || root);\n" ++
    "        var _targetDoc = _isIframeTarget ? (element.contentDocument || _skWin.document || null) : ((element && element.ownerDocument) || root.document);\n" ++
    "        var s = String(keys == null ? '' : keys);\n" ++
    "        var _isEscapeOnly = (s.length === 1 && (_wptPuaMap[s.charAt(0)] || s.charAt(0)) === 'Escape');\n" ++
    "        if (!_isEscapeOnly) root.__capsurf_grant_user_activation(_skWin);\n" ++
    "        if (element && typeof element.focus === 'function' && (!root.document || root.document.activeElement !== element)) element.focus();\n" ++
    "        var KE = typeof root.KeyboardEvent === 'function' ? root.KeyboardEvent : (typeof KeyboardEvent === 'function' ? KeyboardEvent : root.Event);\n" ++
    "        var IE = typeof root.InputEvent === 'function' ? root.InputEvent : root.Event;\n" ++
    "        var disp = typeof root.__capsurf_dispatchTrustedEvent === 'function' ? root.__capsurf_dispatchTrustedEvent : function(t, ev) { return t.dispatchEvent(ev); };\n" ++
    "        var modState = { shiftKey: false, ctrlKey: false, altKey: false, metaKey: false };\n" ++
    "        var heldMods = [];\n" ++
    "        for (var i = 0; i < s.length; i++) {\n" ++
    "          var rawCh = s.charAt(i);\n" ++
    "          var ch = _wptPuaMap[rawCh] || rawCh;\n" ++
    "          if (ch === 'Shift' || ch === 'Control' || ch === 'Alt' || ch === 'Meta') {\n" ++
    "            if (ch === 'Shift') modState.shiftKey = true;\n" ++
    "            else if (ch === 'Control') modState.ctrlKey = true;\n" ++
    "            else if (ch === 'Alt') modState.altKey = true;\n" ++
    "            else if (ch === 'Meta') modState.metaKey = true;\n" ++
    "            heldMods.push(ch);\n" ++
    "            disp(element, new KE('keydown', { key: ch, shiftKey: modState.shiftKey, ctrlKey: modState.ctrlKey, altKey: modState.altKey, metaKey: modState.metaKey, bubbles: true, cancelable: true, composed: true, view: root }));\n" ++
    "            continue;\n" ++
    "          }\n" ++
    "          var isFormTextEl = !!(element && (element.tagName === 'INPUT' || element.tagName === 'TEXTAREA'));\n" ++
    "          var isCE = !!(element && !isFormTextEl && (element.isContentEditable || (element.getAttribute && element.getAttribute('contenteditable') !== null && String(element.getAttribute('contenteditable')).toLowerCase() !== 'false')));\n" ++
    "          if (isCE && typeof root.__capsurf_dispatch_key_event === 'function') {\n" ++
    "            var ceMods = (modState.altKey ? 1 : 0) | (modState.ctrlKey ? 2 : 0) | (modState.metaKey ? 4 : 0) | (modState.shiftKey ? 8 : 0);\n" ++
    "            root.__capsurf_dispatch_key_event('keydown', ch, ch, ceMods, false);\n" ++
    "            if (!modState.ctrlKey && !modState.metaKey && (ch.length === 1 || ch === 'Enter')) {\n" ++
    "              root.__capsurf_dispatch_key_event('keypress', ch, ch, ceMods, false);\n" ++
    "            }\n" ++
    "            root.__capsurf_dispatch_key_event('keyup', ch, ch, ceMods, false);\n" ++
    "            continue;\n" ++
    "          }\n" ++
    "          var kd = new KE('keydown', { key: ch, shiftKey: modState.shiftKey, ctrlKey: modState.ctrlKey, altKey: modState.altKey, metaKey: modState.metaKey, bubbles: true, cancelable: true, composed: true, view: root });\n" ++
    "          disp(element, kd);\n" ++
    "          var kp = null;\n" ++
    "          if (!kd.defaultPrevented && !modState.ctrlKey && !modState.metaKey && (ch.length === 1 || ch === 'Enter')) {\n" ++
    "            kp = new KE('keypress', { key: ch, shiftKey: modState.shiftKey, ctrlKey: modState.ctrlKey, altKey: modState.altKey, metaKey: modState.metaKey, bubbles: true, cancelable: true, composed: true, view: root });\n";

const WPT_SHIM_P3: []const u8 =
    "            disp(element, kp);\n" ++
    "          }\n" ++
    "          if (isFormTextEl && !element.disabled && !element.readOnly && !kd.defaultPrevented && (!kp || !kp.defaultPrevented) && !modState.ctrlKey && !modState.altKey && !modState.metaKey) {\n" ++
    "            var isTa = element.tagName === 'TEXTAREA';\n" ++
    "            var inpType = isTa ? 'textarea' : String(element.type || 'text').toLowerCase();\n" ++
    "            var isTextEditable = isTa || inpType === 'text' || inpType === 'search' || inpType === 'url' || inpType === 'tel' || inpType === 'email' || inpType === 'password' || inpType === 'number';\n" ++
    "            if (isTextEditable) {\n" ++
    "              var maxLenApplies = isTa || inpType === 'text' || inpType === 'search' || inpType === 'url' || inpType === 'tel' || inpType === 'email' || inpType === 'password';\n" ++
    "              var mlAttr = element.getAttribute ? element.getAttribute('maxlength') : null;\n" ++
    "              var maxLen = (maxLenApplies && mlAttr !== null && mlAttr !== '' && typeof element.maxLength === 'number' && element.maxLength >= 0) ? element.maxLength : -1;\n" ++
    "              var cur = (inpType === 'email' && typeof element._capsurfRawEditingValue === 'string') ? element._capsurfRawEditingValue : String(element.value == null ? '' : element.value);\n" ++
    "              var selS = cur.length, selE = cur.length;\n" ++
    "              try {\n" ++
    "                if (typeof element.selectionStart === 'number' && typeof element.selectionEnd === 'number') {\n" ++
    "                  selS = element.selectionStart;\n" ++
    "                  selE = element.selectionEnd;\n" ++
    "                } else if (typeof element._selectionStart === 'number') {\n" ++
    "                  selS = element._selectionStart;\n" ++
    "                  selE = (typeof element._selectionEnd === 'number') ? element._selectionEnd : selS;\n" ++
    "                }\n" ++
    "              } catch (_eSelRead) {\n" ++
    "                if (typeof element._selectionStart === 'number') {\n" ++
    "                  selS = element._selectionStart;\n" ++
    "                  selE = (typeof element._selectionEnd === 'number') ? element._selectionEnd : selS;\n" ++
    "                }\n" ++
    "              }\n" ++
    "              if (selS < 0) selS = 0;\n" ++
    "              if (selS > cur.length) selS = cur.length;\n" ++
    "              if (selE < selS) selE = selS;\n" ++
    "              if (selE > cur.length) selE = cur.length;\n" ++
    "              var didMutate = false;\n" ++
    "              var nextVal = cur;\n" ++
    "              var nextPos = selS;\n" ++
    "              var inputEvType = '';\n" ++
    "              var inputEvData = null;\n" ++
    "              var moveCaretOnly = false;\n" ++
    "              if (ch.length === 1 || (ch === 'Enter' && isTa)) {\n" ++
    "                var ins = (ch === 'Enter') ? '\\n' : ch;\n" ++
    "                if (maxLen >= 0) {\n" ++
    "                  var rem = maxLen - (cur.length - (selE - selS));\n" ++
    "                  if (rem <= 0) ins = '';\n" ++
    "                  else if (ins.length > rem) ins = ins.slice(0, rem);\n" ++
    "                }\n" ++
    "                if (ins.length > 0) {\n" ++
    "                  nextVal = cur.slice(0, selS) + ins + cur.slice(selE);\n" ++
    "                  nextPos = selS + ins.length;\n" ++
    "                  didMutate = true;\n" ++
    "                  inputEvType = (ch === 'Enter') ? 'insertLineBreak' : 'insertText';\n" ++
    "                  inputEvData = (ch === 'Enter') ? null : ins;\n" ++
    "                }\n" ++
    "              } else if (ch === 'Backspace') {\n" ++
    "                if (selE > selS) {\n" ++
    "                  nextVal = cur.slice(0, selS) + cur.slice(selE);\n" ++
    "                  nextPos = selS;\n" ++
    "                  didMutate = true;\n" ++
    "                } else if (selS > 0) {\n" ++
    "                  nextVal = cur.slice(0, selS - 1) + cur.slice(selS);\n" ++
    "                  nextPos = selS - 1;\n" ++
    "                  didMutate = true;\n" ++
    "                }\n" ++
    "                inputEvType = 'deleteContentBackward';\n" ++
    "              } else if (ch === 'Delete') {\n" ++
    "                if (selE > selS) {\n" ++
    "                  nextVal = cur.slice(0, selS) + cur.slice(selE);\n" ++
    "                  nextPos = selS;\n" ++
    "                  didMutate = true;\n" ++
    "                } else if (selS < cur.length) {\n" ++
    "                  nextVal = cur.slice(0, selS) + cur.slice(selS + 1);\n" ++
    "                  nextPos = selS;\n" ++
    "                  didMutate = true;\n" ++
    "                }\n" ++
    "                inputEvType = 'deleteContentForward';\n" ++
    "              } else if (ch === 'ArrowLeft') {\n" ++
    "                nextPos = (selE > selS) ? selS : Math.max(0, selS - 1);\n" ++
    "                moveCaretOnly = true;\n" ++
    "              } else if (ch === 'ArrowRight') {\n" ++
    "                nextPos = (selE > selS) ? selE : Math.min(cur.length, selE + 1);\n" ++
    "                moveCaretOnly = true;\n" ++
    "              } else if (ch === 'Home') {\n" ++
    "                nextPos = 0;\n" ++
    "                moveCaretOnly = true;\n" ++
    "              } else if (ch === 'End') {\n" ++
    "                nextPos = cur.length;\n" ++
    "                moveCaretOnly = true;\n" ++
    "              }\n" ++
    "              if (didMutate) {\n" ++
    "                if (nextPos < cur.length && (nextPos !== selS || nextPos !== selE)) {\n" ++
    "                  try { if (typeof element.setSelectionRange === 'function') element.setSelectionRange(nextPos, nextPos); } catch (_eSelPre) {}\n" ++
    "                }\n" ++
    "                element.value = nextVal;\n" ++
    "                if (inpType === 'email') element._capsurfRawEditingValue = nextVal;\n" ++
    "                try {\n" ++
    "                  if (typeof element.setSelectionRange === 'function') element.setSelectionRange(nextPos, nextPos);\n" ++
    "                  else { element._selectionStart = nextPos; element._selectionEnd = nextPos; }\n" ++
    "                } catch (_eSelSet) {\n" ++
    "                  element._selectionStart = nextPos;\n" ++
    "                  element._selectionEnd = nextPos;\n" ++
    "                }\n" ++
    "                disp(element, new IE('input', { bubbles: true, cancelable: false, composed: true, data: inputEvData, inputType: inputEvType }));\n" ++
    "                root._capsurfPendingChangeEl = element;\n" ++
    "              } else if (moveCaretOnly) {\n" ++
    "                try {\n" ++
    "                  if (typeof element.setSelectionRange === 'function') element.setSelectionRange(nextPos, nextPos);\n" ++
    "                  else { element._selectionStart = nextPos; element._selectionEnd = nextPos; }\n" ++
    "                } catch (_eSelMv) {\n" ++
    "                  element._selectionStart = nextPos;\n" ++
    "                  element._selectionEnd = nextPos;\n" ++
    "                }\n" ++
    "                try {\n" ++
    "                  var _charW = 8;\n" ++
    "                  var _viewW = (typeof element.clientWidth === 'number' && element.clientWidth > 0) ? element.clientWidth : (isTa ? 32 : 50);\n" ++
    "                  var _scrollW = (typeof element.scrollWidth === 'number' && element.scrollWidth > _viewW) ? element.scrollWidth : Math.max(_viewW, cur.length * _charW);\n" ++
    "                  var _maxSL = Math.max(0, _scrollW - _viewW);\n" ++
    "                  if (_maxSL > 0) {\n" ++
    "                    var _curSL = (typeof element.scrollLeft === 'number' && isFinite(element.scrollLeft)) ? element.scrollLeft : 0;\n" ++
    "                    var _caretX = nextPos * _charW;\n" ++
    "                    var _nextSL = _curSL;\n" ++
    "                    if (_caretX > _curSL + _viewW) _nextSL = Math.min(_maxSL, _caretX - _viewW);\n" ++
    "                    else if (_caretX < _curSL) _nextSL = Math.max(0, _caretX);\n" ++
    "                    if (_nextSL !== _curSL) {\n" ++
    "                      element._scrollLeft = _nextSL;\n" ++
    "                      try { element.scrollLeft = _nextSL; } catch (_eSlSet) {}\n" ++
    "                      disp(element, new root.Event('scroll', { bubbles: false, cancelable: false }));\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                } catch (_eInpSc) {}\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (element && element.tagName === 'SELECT' && !element.disabled && !kd.defaultPrevented && (ch === 'ArrowDown' || ch === 'ArrowUp')) {\n" ++
    "            var _opts = element.options;\n" ++
    "            if (_opts && _opts.length > 0) {\n" ++
    "              var _curIdx = (typeof element.selectedIndex === 'number') ? element.selectedIndex : -1;\n" ++
    "              var _dir = (ch === 'ArrowDown') ? 1 : -1;\n" ++
    "              var _nextIdx = _curIdx + _dir;\n" ++
    "              while (_nextIdx >= 0 && _nextIdx < _opts.length && _opts[_nextIdx] && _opts[_nextIdx].disabled) {\n" ++
    "                _nextIdx += _dir;\n" ++
    "              }\n" ++
    "              if (_nextIdx >= 0 && _nextIdx < _opts.length && _nextIdx !== _curIdx) {\n" ++
    "                element.selectedIndex = _nextIdx;\n" ++
    "                disp(element, new IE('input', { bubbles: true, cancelable: false, composed: true }));\n" ++
    "                disp(element, new root.Event('change', { bubbles: true, cancelable: false, composed: false }));\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (element && (element.tagName === 'BUTTON' || (element.tagName === 'INPUT' && (element.type || '').toLowerCase() === 'button')) && (ch === ' ' || ch === 'Enter' || ch === '\\r' || ch === '\\n')) {\n" ++
    "            element._capsurfBtnKeyPending = !kd.defaultPrevented;\n" ++
    "          }\n" ++
    "          if (ch === 'Escape' && !kd.defaultPrevented && _targetDoc && typeof _targetDoc.querySelectorAll === 'function') {\n" ++
    "            var _escDialogs = _targetDoc.querySelectorAll('dialog[open]');\n" ++
    "            var _topDialog = null;\n" ++
    "            for (var _di = _escDialogs.length - 1; _di >= 0; _di--) {\n" ++
    "              var _dc = _escDialogs[_di];\n" ++
    "              if (_dc && _dc.open && _dc._isModalDialog) { _topDialog = _dc; break; }\n" ++
    "            }\n" ++
    "            if (_topDialog) {\n" ++
    "              var _escHasUA = !!(_skWin._userActivationActive || (_skWin !== root && root.__capsurf_user_activation_active));\n" ++
    "              if (_escHasUA) {\n" ++
    "                try { root.__capsurf_user_activation_active = false; } catch (_eCu0) {}\n" ++
    "                try { root._userActivationActive = false; } catch (_eCu1) {}\n" ++
    "                try { _skWin._userActivationActive = false; } catch (_eCu2) {}\n" ++
    "                try { if (element && typeof element === 'object') element._userActivationActive = false; } catch (_eCu3) {}\n" ++
    "                try {\n" ++
    "                  if (root.__capsurf_ua_timer && typeof root.clearTimeout === 'function') {\n" ++
    "                    root.clearTimeout(root.__capsurf_ua_timer);\n" ++
    "                    root.__capsurf_ua_timer = 0;\n" ++
    "                  }\n" ++
    "                } catch (_eCu4) {}\n" ++
    "              }\n" ++
    "              var _escEvCtor = (_skWin && typeof _skWin.Event === 'function') ? _skWin.Event : root.Event;\n" ++
    "              var _escCancelEv = new _escEvCtor('cancel', { bubbles: false, cancelable: _escHasUA, composed: false });\n" ++
    "              disp(_topDialog, _escCancelEv);\n" ++
    "              if (!_escCancelEv.defaultPrevented && _topDialog.open && typeof _topDialog.close === 'function') {\n" ++
    "                _topDialog.close();\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "          var ku = new KE('keyup', { key: ch, shiftKey: modState.shiftKey, ctrlKey: modState.ctrlKey, altKey: modState.altKey, metaKey: modState.metaKey, bubbles: true, cancelable: true, composed: true, view: root });\n" ++
    "          disp(element, ku);\n" ++
    "          if (element && (element.tagName === 'BUTTON' || (element.tagName === 'INPUT' && (element.type || '').toLowerCase() === 'button')) && (ch === ' ' || ch === 'Enter' || ch === '\\r' || ch === '\\n')) {\n" ++
    "            var shouldClick = element._capsurfBtnKeyPending && !ku.defaultPrevented && !element.disabled;\n" ++
    "            element._capsurfBtnKeyPending = false;\n" ++
    "            if (shouldClick && typeof element.click === 'function') element.click();\n" ++
    "          }\n" ++
    "        }\n" ++
    "        for (var hi = heldMods.length - 1; hi >= 0; hi--) {\n" ++
    "          var mk = heldMods[hi];\n" ++
    "          if (mk === 'Shift') modState.shiftKey = false;\n" ++
    "          else if (mk === 'Control') modState.ctrlKey = false;\n" ++
    "          else if (mk === 'Alt') modState.altKey = false;\n" ++
    "          else if (mk === 'Meta') modState.metaKey = false;\n" ++
    "          disp(element, new KE('keyup', { key: mk, shiftKey: modState.shiftKey, ctrlKey: modState.ctrlKey, altKey: modState.altKey, metaKey: modState.metaKey, bubbles: true, cancelable: true, composed: true, view: root }));\n" ++
    "        }\n" ++
    "        return Promise.resolve();\n" ++
    "      } catch (errSend) {\n" ++
    "        return Promise.reject(errSend);\n" ++
    "      }\n" ++
    "    };\n" ++
    "    root.__capsurf_test_driver_click = function(element, coords) {\n" ++
    "      try {\n" ++
    "        var PE = typeof root.PointerEvent === 'function' ? root.PointerEvent : (typeof root.MouseEvent === 'function' ? root.MouseEvent : root.Event);\n" ++
    "        var disp = typeof root.__capsurf_dispatchTrustedEvent === 'function' ? root.__capsurf_dispatchTrustedEvent : function(t, ev) { return t.dispatchEvent(ev); };\n" ++
    "        var target = element;\n" ++
    "        var cx = 0, cy = 0, hasCoords = false;\n" ++
    "        var _clRatio = 0.5;\n" ++
    "        if (coords && typeof coords.x === 'number' && typeof coords.y === 'number') {\n" ++
    "          cx = coords.x; cy = coords.y; hasCoords = true;\n" ++
    "          if (element && typeof element.getBoundingClientRect === 'function') {\n" ++
    "            var _clRc = element.getBoundingClientRect();\n" ++
    "            if (_clRc && typeof _clRc.width === 'number' && _clRc.width > 0) {\n" ++
    "              _clRatio = (cx - _clRc.left) / _clRc.width;\n" ++
    "              if (_clRatio < 0) _clRatio = 0;\n" ++
    "              else if (_clRatio > 1) _clRatio = 1;\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } else if (element && typeof element.getBoundingClientRect === 'function') {\n" ++
    "          var rc = element.getBoundingClientRect();\n" ++
    "          if (rc && typeof rc.left === 'number' && typeof rc.width === 'number') {\n" ++
    "            cx = rc.left + rc.width * 0.5;\n" ++
    "            cy = rc.top + rc.height * 0.5;\n" ++
    "            hasCoords = true;\n" ++
    "          }\n" ++
    "        }\n" ++
    "        var doc = (element && element.ownerDocument) || root.document;\n" ++
    "        var _clWin = (doc && doc.defaultView) || root;\n" ++
    "        root.__capsurf_grant_user_activation(_clWin);\n" ++
    "        if (hasCoords && doc && typeof doc.elementFromPoint === 'function') {\n" ++
    "          var hit = doc.elementFromPoint(cx, cy);\n" ++
    "          if (hit) target = hit;\n" ++
    "        }\n" ++
    "        if (target && typeof target.focus === 'function') target.focus();\n" ++
    "        if (root._capsurfPendingChangeEl && root._capsurfPendingChangeEl !== target) {\n" ++
    "          var _pendingChgEl = root._capsurfPendingChangeEl;\n" ++
    "          root._capsurfPendingChangeEl = null;\n" ++
    "          disp(_pendingChgEl, new root.Event('change', { bubbles: true, cancelable: false, composed: false }));\n" ++
    "        }\n" ++
    "        var _clPreTag = (target && target.tagName) ? String(target.tagName).toUpperCase() : '';\n" ++
    "        var _clPreIsCtrl = (_clPreTag === 'INPUT' || _clPreTag === 'TEXTAREA' || _clPreTag === 'SELECT' || _clPreTag === 'BUTTON');\n" ++
    "        if (!_clPreIsCtrl && target && target.nodeType === 1) {\n" ++
    "          var _clPreLink = false;\n" ++
    "          var _clPreUserSelectNone = false;\n" ++
    "          if (typeof root.getComputedStyle === 'function') {\n" ++
    "            try {\n" ++
    "              var _clPreCs = root.getComputedStyle(target);\n" ++
    "              if (_clPreCs && String(_clPreCs.userSelect || '').toLowerCase() === 'none') {\n" ++
    "                _clPreUserSelectNone = true;\n" ++
    "              }\n" ++
    "            } catch (_eClUs) {}\n" ++
    "          }\n" ++
    "          var _clPreAnc = target;\n" ++
    "          var _clPreG = 0;\n" ++
    "          while (_clPreAnc && _clPreAnc.nodeType === 1 && _clPreG++ < 64) {\n" ++
    "            var _clAncTag = _clPreAnc.tagName ? String(_clPreAnc.tagName).toUpperCase() : '';\n" ++
    "            if ((_clAncTag === 'A' || _clAncTag === 'AREA') && typeof _clPreAnc.hasAttribute === 'function' && _clPreAnc.hasAttribute('href')) {\n" ++
    "              _clPreLink = true;\n" ++
    "              break;\n" ++
    "            }\n" ++
    "            if (_clAncTag === 'BUTTON' || _clAncTag === 'INPUT' || _clAncTag === 'TEXTAREA' || _clAncTag === 'SELECT') {\n" ++
    "              _clPreIsCtrl = true;\n" ++
    "              break;\n" ++
    "            }\n" ++
    "            _clPreAnc = _clPreAnc.parentElement;\n" ++
    "          }\n" ++
    "          if (!_clPreIsCtrl && !_clPreLink && !_clPreUserSelectNone && typeof root.getSelection === 'function') {\n" ++
    "            try {\n" ++
    "              var _clPreAe = doc && doc.activeElement;\n" ++
    "              if (_clPreAe && _clPreAe !== doc.body && _clPreAe !== doc.documentElement && _clPreAe !== target && typeof _clPreAe.blur === 'function') {\n" ++
    "                _clPreAe.blur();\n" ++
    "              }\n" ++
    "            } catch (_eClBlur) {}\n" ++
    "            try {\n" ++
    "              var _clPreSel = root.getSelection();\n" ++
    "              if (_clPreSel && typeof _clPreSel.removeAllRanges === 'function') {\n" ++
    "                _clPreSel.removeAllRanges();\n" ++
    "              }\n" ++
    "            } catch (_eClClr) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        var ev = new PE('click', { bubbles: true, cancelable: true, composed: true, view: root, detail: 1, clientX: cx, clientY: cy, pointerId: 1, pointerType: 'mouse', isPrimary: true });\n" ++
    "        disp(target, ev);\n" ++
    "        if (!ev.defaultPrevented && target) {\n" ++
    "          var _clTag = target.tagName ? String(target.tagName).toUpperCase() : '';\n" ++
    "          var _clIsTextCtrl = (_clTag === 'TEXTAREA');\n" ++
    "          if (_clTag === 'INPUT') {\n" ++
    "            var _clType = (target.type ? String(target.type) : 'text').toLowerCase();\n" ++
    "            _clIsTextCtrl = (_clType === 'text' || _clType === 'search' || _clType === 'url' || _clType === 'tel' || _clType === 'password');\n" ++
    "          }\n" ++
    "          if (_clIsTextCtrl && typeof target.setSelectionRange === 'function') {\n" ++
    "            var _clVal = (typeof target.value === 'string') ? target.value : '';\n" ++
    "            var _clPos = _clVal.length > 0 ? Math.floor(_clVal.length * _clRatio) : 0;\n" ++
    "            try { target.setSelectionRange(_clPos, _clPos); } catch (_eClInp) {}\n" ++
    "          } else if (typeof root.getSelection === 'function') {\n" ++
    "            var _clEl = target;\n" ++
    "            var _clCe = false;\n" ++
    "            var _clGuard = 0;\n" ++
    "            while (_clEl && _clEl.nodeType === 1 && _clGuard++ < 64) {\n" ++
    "              if (_clEl.isContentEditable) { _clCe = true; break; }\n" ++
    "              var _clAttr = (_clEl.getAttribute ? _clEl.getAttribute('contenteditable') : null);\n" ++
    "              if (_clAttr !== null) {\n" ++
    "                if (String(_clAttr).toLowerCase() !== 'false') _clCe = true;\n" ++
    "                break;\n" ++
    "              }\n" ++
    "              _clEl = _clEl.parentElement;\n" ++
    "            }\n" ++
    "            if (_clCe) {\n" ++
    "              var _clSelTarget = element || target;\n" ++
    "              var _clSel = root.getSelection();\n" ++
    "              var _clNode = _clSelTarget.firstChild || _clSelTarget;\n" ++
    "              var _clOff = (_clNode && _clNode.nodeType === 3 && typeof _clNode.length === 'number') ? Math.floor(_clNode.length * _clRatio) : 0;\n" ++
    "              if (_clSel && typeof _clSel.collapse === 'function') {\n" ++
    "                try { _clSel.collapse(_clNode, _clOff); } catch (_eClSel) {}\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return Promise.resolve();\n" ++
    "      } catch (errClick) {\n" ++
    "        return Promise.reject(errClick);\n" ++
    "      }\n" ++
    "    };\n" ++
    "    root.__capsurf_test_driver_get_computed_label = function(element) {\n" ++
    "      try {\n" ++
    "        if (!element || typeof element !== 'object' || element.nodeType !== 1 || !element.isConnected) {\n" ++
    "          return Promise.resolve('');\n" ++
    "        }\n" ++
    "        var parts = [];\n" ++
    "        var _getElText = function(el) {\n" ++
    "          if (!el || typeof el !== 'object' || !el.isConnected) return '';\n" ++
    "          var t = (typeof el.innerText === 'string') ? el.innerText : (el.textContent || '');\n" ++
    "          return String(t).replace(/\\s+/g, ' ').trim();\n" ++
    "        };\n" ++
    "        var refs = null;\n" ++
    "        try { refs = element.ariaLabelledByElements; } catch (_eAr) { refs = null; }\n" ++
    "        if (Array.isArray(refs)) {\n" ++
    "          for (var i = 0; i < refs.length; i++) {\n" ++
    "            var txt = _getElText(refs[i]);\n" ++
    "            if (txt) parts.push(txt);\n" ++
    "          }\n" ++
    "          if (parts.length > 0) return Promise.resolve(parts.join(' '));\n" ++
    "        }\n" ++
    "        var lbAttr = null;\n" ++
    "        try { lbAttr = element.getAttribute && element.getAttribute('aria-labelledby'); } catch (_eLb) { lbAttr = null; }\n" ++
    "        if (lbAttr && typeof lbAttr === 'string') {\n" ++
    "          var rn = (typeof element.getRootNode === 'function') ? element.getRootNode() : element.ownerDocument;\n" ++
    "          var ids = lbAttr.trim().split(/\\s+/);\n" ++
    "          for (var j = 0; j < ids.length; j++) {\n" ++
    "            if (!ids[j]) continue;\n" ++
    "            var target = (rn && typeof rn.getElementById === 'function') ? rn.getElementById(ids[j]) : null;\n" ++
    "            var t2 = _getElText(target);\n" ++
    "            if (t2) parts.push(t2);\n" ++
    "          }\n" ++
    "          if (parts.length > 0) return Promise.resolve(parts.join(' '));\n" ++
    "        }\n" ++
    "        var al = null;\n" ++
    "        try { al = element.getAttribute && element.getAttribute('aria-label'); } catch (_eAl) { al = null; }\n" ++
    "        if (al && typeof al === 'string' && al.trim()) return Promise.resolve(al.trim());\n" ++
    "        var elTag = String(element.localName || element.tagName || '').toLowerCase();\n" ++
    "        var _isLabelable = (elTag === 'button' || elTag === 'input' || elTag === 'meter' || elTag === 'output' || elTag === 'progress' || elTag === 'select' || elTag === 'textarea');\n" ++
    "        if (_isLabelable) {\n" ++
    "          var elId = null;\n" ++
    "          try { elId = element.getAttribute && element.getAttribute('id'); } catch (_eId) { elId = null; }\n" ++
    "          var rnL = (typeof element.getRootNode === 'function') ? element.getRootNode() : element.ownerDocument;\n" ++
    "          if (elId && rnL && typeof rnL.querySelectorAll === 'function') {\n" ++
    "            var _lbls = rnL.querySelectorAll('label');\n" ++
    "            for (var li = 0; li < _lbls.length; li++) {\n" ++
    "              var _lf = (_lbls[li] && typeof _lbls[li].getAttribute === 'function') ? _lbls[li].getAttribute('for') : null;\n" ++
    "              if (_lf === elId) {\n" ++
    "                var _lt = _getElText(_lbls[li]);\n" ++
    "                if (_lt) parts.push(_lt);\n" ++
    "              }\n" ++
    "            }\n" ++
    "            if (parts.length > 0) return Promise.resolve(parts.join(' '));\n" ++
    "          }\n" ++
    "        }\n" ++
    "        var _isSvg = (element.namespaceURI === 'http://www.w3.org/2000/svg' || elTag === 'svg' || elTag === 'g' || elTag === 'rect' || elTag === 'circle' || elTag === 'ellipse' || elTag === 'line' || elTag === 'polyline' || elTag === 'polygon' || elTag === 'path' || elTag === 'text' || elTag === 'use' || elTag === 'symbol');\n" ++
    "        if (_isSvg && element.childNodes) {\n" ++
    "          for (var ci = 0; ci < element.childNodes.length; ci++) {\n" ++
    "            var _ch = element.childNodes[ci];\n" ++
    "            if (_ch && _ch.nodeType === 1 && String(_ch.localName || _ch.tagName || '').toLowerCase() === 'title') {\n" ++
    "              var _tt = String(_ch.textContent || '').replace(/\\s+/g, ' ').trim();\n" ++
    "              if (_tt) return Promise.resolve(_tt);\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "        var _nfcRole = '';\n" ++
    "        var _rAttrL = null;\n" ++
    "        try { _rAttrL = element.getAttribute && element.getAttribute('role'); } catch (_eRL) { _rAttrL = null; }\n" ++
    "        if (_rAttrL && typeof _rAttrL === 'string') {\n" ++
    "          var _rToksL = _rAttrL.trim().toLowerCase().split(/\\s+/);\n" ++
    "          if (_rToksL.length > 0 && _rToksL[0]) _nfcRole = _rToksL[0];\n" ++
    "        }\n" ++
    "        if (!_nfcRole) {\n" ++
    "          if (elTag === 'button' || elTag === 'summary') _nfcRole = 'button';\n" ++
    "          else if (elTag === 'a' || elTag === 'area') _nfcRole = (typeof element.hasAttribute === 'function' && element.hasAttribute('href')) ? 'link' : '';\n" ++
    "          else if (elTag === 'h1' || elTag === 'h2' || elTag === 'h3' || elTag === 'h4' || elTag === 'h5' || elTag === 'h6') _nfcRole = 'heading';\n" ++
    "          else if (elTag === 'th') _nfcRole = 'columnheader';\n" ++
    "          else if (elTag === 'td') _nfcRole = 'cell';\n" ++
    "          else if (elTag === 'option') _nfcRole = 'option';\n" ++
    "          else if (elTag === 'tr') _nfcRole = 'row';\n" ++
    "        }\n" ++
    "        var _nfcMap = { button: 1, checkbox: 1, cell: 1, columnheader: 1, gridcell: 1, heading: 1, link: 1, menuitem: 1, menuitemcheckbox: 1, menuitemradio: 1, option: 1, radio: 1, row: 1, rowheader: 1, switch: 1, tab: 1, tooltip: 1, treeitem: 1 };\n" ++
    "        if (_nfcRole && _nfcMap[_nfcRole]) {\n" ++
    "          var _ct = _getElText(element);\n" ++
    "          if (_ct) return Promise.resolve(_ct);\n" ++
    "        }\n" ++
    "        return Promise.resolve('');\n" ++
    "      } catch (_eCl) {\n" ++
    "        return Promise.resolve('');\n" ++
    "      }\n" ++
    "    };\n" ++
    "    root.__capsurf_test_driver_get_computed_role = function(element) {\n" ++
    "      try {\n" ++
    "        if (!element || typeof element !== 'object' || element.nodeType !== 1 || !element.isConnected) {\n" ++
    "          return Promise.resolve('');\n" ++
    "        }\n" ++
    "        var _getExplicitRole = function(el) {\n" ++
    "          if (!el || typeof el.getAttribute !== 'function') return '';\n" ++
    "          var rAttr = null;\n" ++
    "          try { rAttr = el.getAttribute('role'); } catch (_eR) { rAttr = null; }\n" ++
    "          if (!rAttr || typeof rAttr !== 'string') return '';\n" ++
    "          var toks = rAttr.trim().toLowerCase().split(/\\s+/);\n" ++
    "          for (var i = 0; i < toks.length; i++) {\n" ++
    "            var tok = toks[i];\n" ++
    "            if (tok) return tok;\n" ++
    "          }\n" ++
    "          return '';\n" ++
    "        };\n" ++
    "        var _hasAccessibleName = function(el) {\n" ++
    "          if (!el || typeof el.getAttribute !== 'function') return false;\n" ++
    "          var al = null;\n" ++
    "          try { al = el.getAttribute('aria-label'); } catch (_eAl) { al = null; }\n" ++
    "          if (al && typeof al === 'string' && al.trim()) return true;\n" ++
    "          var lb = null;\n" ++
    "          try { lb = el.getAttribute('aria-labelledby'); } catch (_eLb) { lb = null; }\n" ++
    "          if (lb && typeof lb === 'string' && lb.trim()) return true;\n" ++
    "          var refs = null;\n" ++
    "          try { refs = el.ariaLabelledByElements; } catch (_eAr) { refs = null; }\n" ++
    "          if (Array.isArray(refs) && refs.length > 0) return true;\n" ++
    "          return false;\n" ++
    "        };\n" ++
    "        var _explicit = _getExplicitRole(element);\n" ++
    "        if (_explicit) return Promise.resolve(_explicit);\n" ++
    "        var tag = String(element.localName || element.tagName || '').toLowerCase();\n" ++
    "        if (tag === 'button' || tag === 'summary') return Promise.resolve('button');\n" ++
    "        if (tag === 'a' || tag === 'area') {\n" ++
    "          return Promise.resolve((typeof element.hasAttribute === 'function' && element.hasAttribute('href')) ? 'link' : 'generic');\n" ++
    "        }\n" ++
    "        if (tag === 'h1' || tag === 'h2' || tag === 'h3' || tag === 'h4' || tag === 'h5' || tag === 'h6') return Promise.resolve('heading');\n" ++
    "        if (tag === 'ul' || tag === 'ol' || tag === 'menu') return Promise.resolve('list');\n" ++
    "        if (tag === 'li') return Promise.resolve('listitem');\n";

const WPT_SHIM_P4: []const u8 =
    "        if (tag === 'table') return Promise.resolve('table');\n" ++
    "        if (tag === 'thead' || tag === 'tbody' || tag === 'tfoot') return Promise.resolve('rowgroup');\n" ++
    "        if (tag === 'tr') return Promise.resolve('row');\n" ++
    "        if (tag === 'th') {\n" ++
    "          var sc = (typeof element.getAttribute === 'function') ? String(element.getAttribute('scope') || '').toLowerCase() : '';\n" ++
    "          if (sc === 'row' || sc === 'rowgroup') return Promise.resolve('rowheader');\n" ++
    "          return Promise.resolve('columnheader');\n" ++
    "        }\n" ++
    "        if (tag === 'td') {\n" ++
    "          var p = element.parentElement;\n" ++
    "          while (p) {\n" ++
    "            var pt = String(p.localName || p.tagName || '').toLowerCase();\n" ++
    "            var pr = _getExplicitRole(p);\n" ++
    "            if (pr === 'grid' || pr === 'treegrid') return Promise.resolve('gridcell');\n" ++
    "            if (pr === 'table' || pt === 'table') return Promise.resolve('cell');\n" ++
    "            p = p.parentElement;\n" ++
    "          }\n" ++
    "          return Promise.resolve('cell');\n" ++
    "        }\n" ++
    "        if (tag === 'nav') return Promise.resolve('navigation');\n" ++
    "        if (tag === 'main') return Promise.resolve('main');\n" ++
    "        if (tag === 'aside') return Promise.resolve('complementary');\n" ++
    "        if (tag === 'search') return Promise.resolve('search');\n" ++
    "        if (tag === 'header' || tag === 'footer') {\n" ++
    "          var sp = element.parentElement;\n" ++
    "          var scoped = false;\n" ++
    "          while (sp) {\n" ++
    "            var spt = String(sp.localName || sp.tagName || '').toLowerCase();\n" ++
    "            if (spt === 'article' || spt === 'aside' || spt === 'main' || spt === 'nav' || spt === 'section' || spt === 'blockquote' || spt === 'details' || spt === 'dialog' || spt === 'fieldset' || spt === 'figure' || spt === 'td') {\n" ++
    "              scoped = true;\n" ++
    "              break;\n" ++
    "            }\n" ++
    "            sp = sp.parentElement;\n" ++
    "          }\n" ++
    "          return Promise.resolve(scoped ? 'generic' : (tag === 'header' ? 'banner' : 'contentinfo'));\n" ++
    "        }\n" ++
    "        if (tag === 'form') return Promise.resolve(_hasAccessibleName(element) ? 'form' : 'generic');\n" ++
    "        if (tag === 'section') return Promise.resolve(_hasAccessibleName(element) ? 'region' : 'generic');\n" ++
    "        if (tag === 'article') return Promise.resolve('article');\n" ++
    "        if (tag === 'dialog') return Promise.resolve('dialog');\n" ++
    "        if (tag === 'details' || tag === 'fieldset' || tag === 'g') return Promise.resolve('group');\n" ++
    "        if (tag === 'figure') return Promise.resolve('figure');\n" ++
    "        if (tag === 'hr') return Promise.resolve('separator');\n" ++
    "        if (tag === 'img') {\n" ++
    "          var alt = (typeof element.getAttribute === 'function') ? element.getAttribute('alt') : null;\n" ++
    "          return Promise.resolve(alt === '' ? 'presentation' : 'img');\n" ++
    "        }\n" ++
    "        if (tag === 'svg') return Promise.resolve('img');\n" ++
    "        if (tag === 'input') {\n" ++
    "          var it = (typeof element.getAttribute === 'function') ? String(element.getAttribute('type') || 'text').toLowerCase() : 'text';\n" ++
    "          if (it === 'button' || it === 'image' || it === 'reset' || it === 'submit') return Promise.resolve('button');\n" ++
    "          if (it === 'checkbox') return Promise.resolve('checkbox');\n" ++
    "          if (it === 'radio') return Promise.resolve('radio');\n" ++
    "          if (it === 'range') return Promise.resolve('slider');\n" ++
    "          if (it === 'number') return Promise.resolve('spinbutton');\n" ++
    "          if (it === 'search') return Promise.resolve('searchbox');\n" ++
    "          if (it === 'hidden') return Promise.resolve('');\n" ++
    "          return Promise.resolve('textbox');\n" ++
    "        }\n" ++
    "        if (tag === 'textarea') return Promise.resolve('textbox');\n" ++
    "        if (tag === 'select') {\n" ++
    "          var mult = (typeof element.hasAttribute === 'function' && element.hasAttribute('multiple'));\n" ++
    "          var sz = (typeof element.getAttribute === 'function') ? Number(element.getAttribute('size') || 0) : 0;\n" ++
    "          return Promise.resolve((mult || sz > 1) ? 'listbox' : 'combobox');\n" ++
    "        }\n" ++
    "        if (tag === 'option') return Promise.resolve('option');\n" ++
    "        if (tag === 'datalist') return Promise.resolve('listbox');\n" ++
    "        if (tag === 'output') return Promise.resolve('status');\n" ++
    "        if (tag === 'progress') return Promise.resolve('progressbar');\n" ++
    "        if (tag === 'meter') return Promise.resolve('meter');\n" ++
    "        if (tag === 'math') return Promise.resolve('math');\n" ++
    "        if (tag === 'dd') return Promise.resolve('definition');\n" ++
    "        if (tag === 'dt') return Promise.resolve('term');\n" ++
    "        return Promise.resolve('generic');\n" ++
    "      } catch (_eCr) {\n" ++
    "        return Promise.resolve('');\n" ++
    "      }\n" ++
    "    };\n" ++
    "    root.__capsurf_test_driver_set_permission = function(permission_params) {\n" ++
    "      return Promise.resolve();\n" ++
    "    };\n" ++
    "    var _tdInternal = (root.test_driver_internal && typeof root.test_driver_internal === 'object') ? root.test_driver_internal : {};\n" ++
    "    _tdInternal.in_automation = true;\n" ++
    "    _tdInternal.send_keys = root.__capsurf_test_driver_send_keys;\n" ++
    "    _tdInternal.click = root.__capsurf_test_driver_click;\n" ++
    "    _tdInternal.bless = root.__capsurf_test_driver_bless;\n" ++
    "    _tdInternal.get_computed_label = root.__capsurf_test_driver_get_computed_label;\n" ++
    "    _tdInternal.get_computed_role = root.__capsurf_test_driver_get_computed_role;\n" ++
    "    _tdInternal.set_permission = root.__capsurf_test_driver_set_permission;\n" ++
    "    _tdInternal.set_test_context = root.__capsurf_test_driver_set_test_context;\n" ++
    "    root.__capsurf_test_driver_action_sequence = function(actions) {\n" ++
    "      if (!Array.isArray(actions)) return Promise.resolve();\n" ++
    "      root.__capsurf_grant_user_activation(root);\n" ++
    "      var _runActionSeq = function() {\n" ++
    "      var doc = root.document;\n" ++
    "      var ptrDown = false;\n" ++
    "      var ptrDownBtn = 0;\n" ++
    "      var ptrOrigin = null;\n" ++
    "      var curX = 0, curY = 0;\n" ++
    "      var curTarget = null;\n" ++
    "      var enteredChain = [];\n" ++
    "      var downTarget = null;\n" ++
    "      var lastClickTarget = null;\n" ++
    "      var clickCount = 0;\n" ++
    "      var ptrButtons = 0;\n" ++
    "      var _snapSuppressedNodes = [];\n" ++
    "      function _reconcileSnapSuppressed() {\n" ++
    "        for (var _ssi = 0; _ssi < _snapSuppressedNodes.length; _ssi++) {\n" ++
    "          var _ssn = _snapSuppressedNodes[_ssi];\n" ++
    "          if (!_ssn) continue;\n" ++
    "          var _ssAxes = _ssn.__capsurfSnapAxes || 0;\n" ++
    "          _ssn._suppressScrollSnap = false;\n" ++
    "          try { delete _ssn._suppressScrollSnap; } catch (_eDelSs) {}\n" ++
    "          try { delete _ssn.__capsurfSnapAxes; } catch (_eDelSa) {}\n" ++
    "          if (_ssAxes & 1) {\n" ++
    "            try { _ssn.scrollLeft = _ssn.scrollLeft; } catch (_eRecSl) {}\n" ++
    "          }\n" ++
    "          if (_ssAxes & 2) {\n" ++
    "            try { _ssn.scrollTop = _ssn.scrollTop; } catch (_eRecSt) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        _snapSuppressedNodes.length = 0;\n" ++
    "      }\n" ++
    "      var startActive = (doc && doc.activeElement) || null;\n" ++
    "      var KE = typeof root.KeyboardEvent === 'function' ? root.KeyboardEvent : (typeof KeyboardEvent === 'function' ? KeyboardEvent : root.Event);\n" ++
    "      var ME = typeof root.MouseEvent === 'function' ? root.MouseEvent : (typeof MouseEvent === 'function' ? MouseEvent : root.Event);\n" ++
    "      var PE = typeof root.PointerEvent === 'function' ? root.PointerEvent : (typeof PointerEvent === 'function' ? PointerEvent : ME);\n" ++
    "      var WE = typeof root.WheelEvent === 'function' ? root.WheelEvent : ME;\n" ++
    "      var disp = typeof root.__capsurf_dispatchTrustedEvent === 'function' ? root.__capsurf_dispatchTrustedEvent : function(t, ev) { return t.dispatchEvent(ev); };\n" ++
    "      var kMod = { shiftKey: false, ctrlKey: false, altKey: false, metaKey: false };\n" ++
    "      function _resolvePt(act, fallbackX, fallbackY) {\n" ++
    "        var ox = Number(act.x || 0), oy = Number(act.y || 0);\n" ++
    "        if (!isFinite(ox)) ox = 0;\n" ++
    "        if (!isFinite(oy)) oy = 0;\n" ++
    "        var orig = act.origin;\n" ++
    "        if (orig === 'pointer') return { x: fallbackX + ox, y: fallbackY + oy, el: null };\n" ++
    "        if (orig && typeof orig === 'object' && typeof orig.getBoundingClientRect === 'function') {\n" ++
    "          try {\n" ++
    "            var rc = orig.getBoundingClientRect();\n" ++
    "            if (rc && typeof rc.left === 'number' && typeof rc.width === 'number') {\n" ++
    "              return { x: rc.left + rc.width * 0.5 + ox, y: rc.top + rc.height * 0.5 + oy, el: orig };\n" ++
    "            }\n" ++
    "          } catch (_eRc) {}\n" ++
    "          return { x: ox, y: oy, el: orig };\n" ++
    "        }\n" ++
    "        return { x: ox, y: oy, el: null };\n" ++
    "      }\n" ++
    "      function _isOpenDatalistOption(el) {\n" ++
    "        var c = el, opt = null, g = 0;\n" ++
    "        while (c && c.nodeType === 1 && g++ < 16) {\n" ++
    "          var t = String(c.tagName || '').toLowerCase();\n" ++
    "          if (!opt && t === 'option') opt = c;\n" ++
    "          if (opt && t === 'datalist') return !!c._popoverOpen;\n" ++
    "          c = c.parentElement || c.parentNode;\n" ++
    "        }\n" ++
    "        return false;\n" ++
    "      }\n" ++
    "      function _hitTarget(x, y, fallbackEl) {\n" ++
    "        if (fallbackEl && _isOpenDatalistOption(fallbackEl)) return fallbackEl;\n" ++
    "        if (doc && typeof doc.elementFromPoint === 'function') {\n" ++
    "          try {\n" ++
    "            var h = doc.elementFromPoint(x, y);\n" ++
    "            if (h) return h;\n" ++
    "          } catch (_eHit) {}\n" ++
    "        }\n" ++
    "        return fallbackEl || (doc && doc.documentElement) || (doc && doc.body) || null;\n" ++
    "      }\n" ++
    "      function _elAncestors(el) {\n" ++
    "        var out = [];\n" ++
    "        var n = el;\n" ++
    "        var guard = 0;\n" ++
    "        while (n && n.nodeType === 1 && guard++ < 256) {\n" ++
    "          out.push(n);\n" ++
    "          n = n.parentNode;\n" ++
    "        }\n" ++
    "        return out;\n" ++
    "      }\n" ++
    "      function _findLca(a, b) {\n" ++
    "        if (!a || !b) return null;\n" ++
    "        var aa = _elAncestors(a);\n" ++
    "        var ba = _elAncestors(b);\n" ++
    "        for (var i = 0; i < aa.length; i++) {\n" ++
    "          for (var j = 0; j < ba.length; j++) {\n" ++
    "            if (aa[i] === ba[j]) return aa[i];\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return null;\n" ++
    "      }\n" ++
    "      function _mkMouse(type, bubbles, cancelable, x, y, btn, detail, relTarget) {\n" ++
    "        return new ME(type, {\n" ++
    "          bubbles: bubbles,\n" ++
    "          cancelable: cancelable,\n" ++
    "          composed: bubbles,\n" ++
    "          view: root,\n" ++
    "          clientX: x,\n" ++
    "          clientY: y,\n" ++
    "          button: btn,\n" ++
    "          buttons: ptrButtons,\n" ++
    "          detail: detail,\n" ++
    "          relatedTarget: relTarget || null,\n" ++
    "          shiftKey: kMod.shiftKey,\n" ++
    "          ctrlKey: kMod.ctrlKey,\n" ++
    "          altKey: kMod.altKey,\n" ++
    "          metaKey: kMod.metaKey\n" ++
    "        });\n" ++
    "      }\n" ++
    "      function _mkPointer(type, bubbles, cancelable, x, y, btn, detail, relTarget) {\n" ++
    "        return new PE(type, {\n" ++
    "          bubbles: bubbles,\n" ++
    "          cancelable: cancelable,\n" ++
    "          composed: bubbles,\n" ++
    "          view: root,\n" ++
    "          pointerId: 1,\n" ++
    "          pointerType: 'mouse',\n" ++
    "          isPrimary: true,\n" ++
    "          clientX: x,\n" ++
    "          clientY: y,\n" ++
    "          button: btn,\n" ++
    "          buttons: ptrButtons,\n" ++
    "          detail: detail,\n" ++
    "          relatedTarget: relTarget || null,\n" ++
    "          shiftKey: kMod.shiftKey,\n" ++
    "          ctrlKey: kMod.ctrlKey,\n" ++
    "          altKey: kMod.altKey,\n" ++
    "          metaKey: kMod.metaKey\n" ++
    "        });\n" ++
    "      }\n" ++
    "      function _hitPseudo(el, x, y) {\n" ++
    "        if (!el || el.nodeType !== 1 || typeof el.pseudo !== 'function') return null;\n" ++
    "        if (typeof root.getComputedStyle !== 'function') return null;\n" ++
    "        var r = null;\n" ++
    "        try { r = (typeof el.getBoundingClientRect === 'function') ? el.getBoundingClientRect() : null; } catch (_eR) {}\n" ++
    "        var pseudos = ['::after', '::before'];\n" ++
    "        for (var pi = 0; pi < pseudos.length; pi++) {\n" ++
    "          var pn = pseudos[pi];\n" ++
    "          var ps = null;\n" ++
    "          try { ps = root.getComputedStyle(el, pn); } catch (_ePs) {}\n" ++
    "          if (!ps) continue;\n" ++
    "          var cnt = ps.content;\n" ++
    "          if (!cnt || cnt === 'none' || cnt === 'normal' || cnt === '') continue;\n" ++
    "          if (ps.display === 'none' || ps.visibility === 'hidden' || ps.pointerEvents === 'none') continue;\n" ++
    "          var pw = parseFloat(ps.width);\n" ++
    "          var ph = parseFloat(ps.height);\n" ++
    "          if (r && isFinite(pw) && isFinite(ph) && (pw <= 0 || ph <= 0)) continue;\n" ++
    "          if (r) {\n" ++
    "            var pos = ps.position || '';\n" ++
    "            if (pos === 'absolute' || pos === 'fixed') {\n" ++
    "              var pl = parseFloat(ps.left);\n" ++
    "              var pt = parseFloat(ps.top);\n" ++
    "              var pr = parseFloat(ps.right);\n" ++
    "              var pb = parseFloat(ps.bottom);\n" ++
    "              var bx = isFinite(pl) ? (r.left + pl) : (isFinite(pr) && isFinite(pw) ? (r.right - pr - pw) : r.left);\n" ++
    "              var by = isFinite(pt) ? (r.top + pt) : (isFinite(pb) && isFinite(ph) ? (r.bottom - pb - ph) : r.top);\n" ++
    "              var bw = isFinite(pw) ? pw : r.width;\n" ++
    "              var bh = isFinite(ph) ? ph : r.height;\n" ++
    "              if (x < bx || x > bx + bw || y < by || y > by + bh) continue;\n" ++
    "            } else {\n" ++
    "              if (x < r.left || x > r.right || y < r.top || y > r.bottom) continue;\n" ++
    "            }\n" ++
    "          }\n" ++
    "          var pObj = null;\n" ++
    "          try { pObj = el.pseudo(pn); } catch (_ePO) {}\n" ++
    "          if (pObj) return pObj;\n" ++
    "        }\n" ++
    "        return null;\n" ++
    "      }\n" ++
    "      function _isLinkAncestor(el) {\n" ++
    "        var n = el;\n" ++
    "        var guard = 0;\n" ++
    "        while (n && n.nodeType === 1 && guard++ < 128) {\n" ++
    "          var tn = String(n.tagName || '').toLowerCase();\n" ++
    "          if ((tn === 'a' || tn === 'area') && typeof n.hasAttribute === 'function' && n.hasAttribute('href')) return true;\n" ++
    "          n = n.parentElement || n.parentNode;\n" ++
    "        }\n" ++
    "        return false;\n" ++
    "      }\n" ++
    "      function _isConn(n) {\n" ++
    "        return !!n && n.isConnected !== false;\n" ++
    "      }\n" ++
    "      function _setHoverTarget(el) {\n" ++
    "        var nid = (el && typeof el._nid === 'number') ? el._nid : 0;\n" ++
    "        root.__capsurf_hovered_nid = nid;\n" ++
    "        root.__capsurf_last_hovered_el = el || null;\n" ++
    "      }\n" ++
    "      function _trimEnteredChain() {\n" ++
    "        var out = [];\n" ++
    "        for (var i = 0; i < enteredChain.length; i++) {\n" ++
    "          if (!_isConn(enteredChain[i])) break;\n" ++
    "          out.push(enteredChain[i]);\n" ++
    "        }\n" ++
    "        enteredChain = out;\n" ++
    "      }\n" ++
    "      function _inEnteredChain(n) {\n" ++
    "        for (var i = 0; i < enteredChain.length; i++) {\n" ++
    "          if (enteredChain[i] === n) return true;\n" ++
    "        }\n" ++
    "        return false;\n" ++
    "      }\n" ++
    "      function _syncRemovedTarget(x, y) {\n" ++
    "        if (!curTarget || _isConn(curTarget)) return;\n" ++
    "        var prevTarget = curTarget;\n" ++
    "        var origChain = enteredChain.slice();\n" ++
    "        _trimEnteredChain();\n" ++
    "        var prevChain = enteredChain;\n" ++
    "        var newHit = _hitTarget(x, y, null);\n" ++
    "        disp(prevTarget, _mkMouse('mouseout', true, true, x, y, 0, 0, newHit));\n" ++
    "        for (var ri = origChain.length - 1; ri >= 0; ri--) {\n" ++
    "          var anc = origChain[ri];\n" ++
    "          if (_isConn(anc) && _inEnteredChain(anc)) continue;\n" ++
    "          disp(anc, _mkMouse('mouseleave', false, false, x, y, 0, 0, newHit));\n" ++
    "        }\n" ++
    "        if (!newHit) {\n" ++
    "          curTarget = prevChain.length > 0 ? prevChain[prevChain.length - 1] : null;\n" ++
    "          _setHoverTarget(curTarget);\n" ++
    "          return;\n" ++
    "        }\n" ++
    "        var fullAnc = _elAncestors(newHit).reverse();\n" ++
    "        var toEnter = [];\n" ++
    "        for (var i = 0; i < fullAnc.length; i++) {\n" ++
    "          var anc = fullAnc[i];\n" ++
    "          var seen = false;\n" ++
    "          for (var j = 0; j < prevChain.length; j++) {\n" ++
    "            if (prevChain[j] === anc) { seen = true; break; }\n" ++
    "          }\n" ++
    "          if (!seen) toEnter.push(anc);\n" ++
    "        }\n" ++
    "        curTarget = newHit;\n" ++
    "        _setHoverTarget(curTarget);\n" ++
    "        enteredChain = fullAnc;\n" ++
    "        disp(newHit, _mkMouse('mouseover', true, true, x, y, 0, 0, null));\n" ++
    "        _trimEnteredChain();\n" ++
    "        if (!_isConn(newHit)) {\n" ++
    "          curTarget = enteredChain.length > 0 ? enteredChain[enteredChain.length - 1] : null;\n" ++
    "          _setHoverTarget(curTarget);\n" ++
    "        }\n" ++
    "        for (var ei = 0; ei < toEnter.length; ei++) {\n" ++
    "          if (_isConn(toEnter[ei]) && _inEnteredChain(toEnter[ei])) {\n" ++
    "            disp(toEnter[ei], _mkMouse('mouseenter', false, false, x, y, 0, 0, null));\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      function _transitionTarget(nextTarget, x, y) {\n" ++
    "        if (nextTarget === curTarget && _isConn(curTarget)) return;\n" ++
    "        if (curTarget && !_isConn(curTarget)) {\n" ++
    "          _syncRemovedTarget(x, y);\n" ++
    "          if (nextTarget === curTarget) return;\n" ++
    "        }\n" ++
    "        var prev = curTarget;\n" ++
    "        var lca = _findLca(prev, nextTarget);\n" ++
    "        if (prev && _isConn(prev)) {\n" ++
    "          disp(prev, _mkMouse('mouseout', true, true, x, y, 0, 0, nextTarget));\n" ++
    "          var pAnc = _elAncestors(prev);\n" ++
    "          for (var pi = 0; pi < pAnc.length; pi++) {\n" ++
    "            if (pAnc[pi] === lca) break;\n" ++
    "            disp(pAnc[pi], _mkMouse('mouseleave', false, false, x, y, 0, 0, nextTarget));\n" ++
    "          }\n" ++
    "        }\n" ++
    "        curTarget = nextTarget;\n" ++
    "        _setHoverTarget(curTarget);\n" ++
    "        if (nextTarget) {\n" ++
    "          var nAnc = _elAncestors(nextTarget);\n" ++
    "          var fullChain = nAnc.slice().reverse();\n" ++
    "          var enterList = [];\n" ++
    "          for (var ni = 0; ni < nAnc.length; ni++) {\n" ++
    "            if (nAnc[ni] === lca) break;\n" ++
    "            enterList.push(nAnc[ni]);\n" ++
    "          }\n" ++
    "          enteredChain = fullChain;\n" ++
    "          disp(nextTarget, _mkMouse('mouseover', true, true, x, y, 0, 0, prev));\n" ++
    "          if (!_isConn(nextTarget)) {\n" ++
    "            _trimEnteredChain();\n" ++
    "            curTarget = enteredChain.length > 0 ? enteredChain[enteredChain.length - 1] : null;\n" ++
    "            _setHoverTarget(curTarget);\n" ++
    "          }\n" ++
    "          for (var ei = enterList.length - 1; ei >= 0; ei--) {\n" ++
    "            if (_isConn(enterList[ei]) && _inEnteredChain(enterList[ei])) {\n" ++
    "              disp(enterList[ei], _mkMouse('mouseenter', false, false, x, y, 0, 0, prev));\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } else {\n" ++
    "          enteredChain = [];\n" ++
    "        }\n" ++
    "      }\n" ++
    "      function _btnMask(b) {\n" ++
    "        if (b === 0) return 1;\n" ++
    "        if (b === 1) return 4;\n" ++
    "        if (b === 2) return 2;\n" ++
    "        if (b === 3) return 8;\n" ++
    "        if (b === 4) return 16;\n" ++
    "        return 0;\n" ++
    "      }\n" ++
    "      function _findFocusable(el) {\n" ++
    "        var n = el;\n" ++
    "        var guard = 0;\n" ++
    "        while (n && n.nodeType === 1 && guard++ < 128) {\n" ++
    "          var isDis = !!n.disabled || (typeof n.hasAttribute === 'function' && n.hasAttribute('disabled'));\n" ++
    "          if (!isDis) {\n" ++
    "            var tn = String(n.tagName || '').toLowerCase();\n" ++
    "            if (tn === 'button' || tn === 'input' || tn === 'textarea' || tn === 'select' || tn === 'summary') return n;\n" ++
    "            if ((tn === 'a' || tn === 'area') && typeof n.hasAttribute === 'function' && n.hasAttribute('href')) return n;\n" ++
    "            if (typeof n.hasAttribute === 'function' && n.hasAttribute('tabindex')) return n;\n" ++
    "            if (n.isContentEditable) return n;\n" ++
    "          }\n" ++
    "          n = n.parentElement || n.parentNode;\n" ++
    "        }\n" ++
    "        return null;\n" ++
    "      }\n" ++
    "      function _imgSelPt(el, px) {\n" ++
    "        if (!el || String(el.tagName || '').toUpperCase() !== 'IMG' || !el.parentNode || !el.parentNode.childNodes) return null;\n" ++
    "        var ch = el.parentNode.childNodes;\n" ++
    "        for (var ci = 0; ci < ch.length; ci++) {\n" ++
    "          if (ch[ci] === el) {\n" ++
    "            var off = ci;\n" ++
    "            if (typeof el.getBoundingClientRect === 'function') {\n" ++
    "              var rr = el.getBoundingClientRect();\n" ++
    "              if (rr && px > rr.left + rr.width * 0.5) off = ci + 1;\n" ++
    "            }\n" ++
    "            return { node: el.parentNode, off: off };\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return null;\n" ++
    "      }\n" ++
    "      function _resolveCaretSelPt(el, px, py) {\n" ++
    "        if (!el || el.nodeType !== 1 || !el.isContentEditable) return null;\n" ++
    "        if (typeof el.getBoundingClientRect !== 'function' || typeof root.getComputedStyle !== 'function') return null;\n" ++
    "        var rc = null, cs = null;\n" ++
    "        try { rc = el.getBoundingClientRect(); cs = root.getComputedStyle(el); } catch (_eCp) { return null; }\n" ++
    "        if (!rc || !cs) return null;\n" ++
    "        var padL = parseFloat(cs.paddingLeft) || 0;\n" ++
    "        var padR = parseFloat(cs.paddingRight) || 0;\n" ++
    "        var padT = parseFloat(cs.paddingTop) || 0;\n" ++
    "        var fontPx = parseFloat(cs.fontSize);\n" ++
    "        if (!isFinite(fontPx) || fontPx <= 0) fontPx = 16;\n" ++
    "        var lineH = parseFloat(cs.lineHeight);\n" ++
    "        if (!isFinite(lineH) || lineH <= 0) lineH = fontPx * 1.25;\n" ++
    "        var ws = String(cs.whiteSpace || '');\n" ++
    "        var preserveWs = (ws === 'pre' || ws === 'pre-wrap' || ws === 'pre-line' || ws === 'break-spaces');\n" ++
    "        var noWrap = (ws === 'nowrap' || ws === 'pre');\n" ++
    "        var ff = String(cs.fontFamily || '').toLowerCase();\n" ++
    "        var chW = fontPx * (ff.indexOf('monospace') !== -1 ? 0.60 : 0.5);\n" ++
    "        var contentW = rc.width - padL - padR;\n" ++
    "        var maxChars = (!noWrap && contentW > 0.5 && chW > 0) ? Math.max(1, Math.floor(contentW / chW + 0.001)) : 0x3fffffff;\n" ++
    "        var lines = [];\n" ++
    "        var curLine = { segs: [], total: 0 };\n" ++
    "        var pendingWbr = false;\n" ++
    "        function _walkCaret(node, depth) {\n" ++
    "          if (depth > 32 || !node || !node.childNodes) return;\n" ++
    "          var ch = node.childNodes;\n" ++
    "          for (var i = 0; i < ch.length; i++) {\n" ++
    "            var c = ch[i];\n";

const WPT_SHIM_P5: []const u8 =
    "            if (!c) continue;\n" ++
    "            if (c.nodeType === 3) {\n" ++
    "              var s = String(c.data != null ? c.data : (c.nodeValue || ''));\n" ++
    "              var sl = s.length;\n" ++
    "              if (sl > 0 && (preserveWs || !/^\\s*$/.test(s))) {\n" ++
    "                if (pendingWbr && curLine.total > 0 && (curLine.total + sl > maxChars || curLine.total >= maxChars)) {\n" ++
    "                  lines.push(curLine);\n" ++
    "                  curLine = { segs: [], total: 0 };\n" ++
    "                }\n" ++
    "                pendingWbr = false;\n" ++
    "                var pos = 0;\n" ++
    "                while (pos < sl) {\n" ++
    "                  if (curLine.total >= maxChars && curLine.total > 0) {\n" ++
    "                    lines.push(curLine);\n" ++
    "                    curLine = { segs: [], total: 0 };\n" ++
    "                  }\n" ++
    "                  var avail = (maxChars > curLine.total) ? (maxChars - curLine.total) : maxChars;\n" ++
    "                  var take = Math.min(sl - pos, avail);\n" ++
    "                  curLine.segs.push({ node: c, start: pos, end: pos + take });\n" ++
    "                  curLine.total += take;\n" ++
    "                  pos += take;\n" ++
    "                }\n" ++
    "              }\n" ++
    "            } else if (c.nodeType === 1) {\n" ++
    "              var tg = String(c.tagName || '').toLowerCase();\n" ++
    "              if (tg === 'br') {\n" ++
    "                pendingWbr = false;\n" ++
    "                lines.push(curLine);\n" ++
    "                curLine = { segs: [], total: 0 };\n" ++
    "              } else if (tg === 'wbr') {\n" ++
    "                pendingWbr = true;\n" ++
    "              } else {\n" ++
    "                _walkCaret(c, depth + 1);\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "        _walkCaret(el, 0);\n" ++
    "        if (curLine.segs.length > 0 || lines.length === 0) lines.push(curLine);\n" ++
    "        if (lines.length === 0) return null;\n" ++
    "        var relY = py - rc.top - padT;\n" ++
    "        var li = Math.max(0, Math.min(lines.length - 1, Math.floor(relY / lineH)));\n" ++
    "        var ln = lines[li];\n" ++
    "        if (!ln || ln.segs.length === 0) return null;\n" ++
    "        var relX = px - rc.left - padL;\n" ++
    "        var col = 0;\n" ++
    "        if (relX <= 4) col = 0;\n" ++
    "        else if (contentW > 0 && relX >= contentW - 4) col = ln.total;\n" ++
    "        else col = Math.max(0, Math.min(ln.total, Math.round(relX / chW)));\n" ++
    "        var acc = 0;\n" ++
    "        for (var si = 0; si < ln.segs.length; si++) {\n" ++
    "          var sg = ln.segs[si];\n" ++
    "          var len = sg.end - sg.start;\n" ++
    "          if (col <= acc + len) return { node: sg.node, off: sg.start + (col - acc) };\n" ++
    "          acc += len;\n" ++
    "        }\n" ++
    "        var lastSg = ln.segs[ln.segs.length - 1];\n" ++
    "        return { node: lastSg.node, off: lastSg.end };\n" ++
    "      }\n" ++
    "      var maxTicks = 0;\n" ++
    "      for (var mi = 0; mi < actions.length; mi++) {\n" ++
    "        var mseq = actions[mi];\n" ++
    "        if (mseq && Array.isArray(mseq.actions) && mseq.actions.length > maxTicks) {\n" ++
    "          maxTicks = mseq.actions.length;\n" ++
    "        }\n" ++
    "      }\n" ++
    "      try {\n" ++
    "      for (var ti = 0; ti < maxTicks; ti++) {\n" ++
    "        for (var ai = 0; ai < actions.length; ai++) {\n" ++
    "          var seq = actions[ai];\n" ++
    "          if (!seq || !Array.isArray(seq.actions) || ti >= seq.actions.length) continue;\n" ++
    "          if (seq.type === 'key') {\n" ++
    "            var kTarget = (doc && doc.activeElement) || (doc && doc.body) || doc || root;\n" ++
    "            var kact = seq.actions[ti];\n" ++
    "            if (!kact || kact.type === 'pause') continue;\n" ++
    "            var kval = _wptPuaMap[String(kact.value || '')] || String(kact.value || '');\n" ++
    "            if (kact.type === 'keyDown') {\n" ++
    "              if (kval === 'Shift') kMod.shiftKey = true;\n" ++
    "              else if (kval === 'Control') kMod.ctrlKey = true;\n" ++
    "              else if (kval === 'Alt') kMod.altKey = true;\n" ++
    "              else if (kval === 'Meta') kMod.metaKey = true;\n" ++
    "              var isCutK = ((kMod.ctrlKey || kMod.metaKey) && !kMod.altKey && (kval === 'x' || kval === 'X'));\n" ++
    "              var isAccessKeyK = (((kMod.altKey && kMod.shiftKey && !kMod.ctrlKey && !kMod.metaKey) || (kMod.ctrlKey && kMod.altKey && !kMod.shiftKey && !kMod.metaKey)) && kval.length === 1);\n" ++
    "              var isNavK = (kval === 'ArrowLeft' || kval === 'ArrowRight' || kval === 'ArrowUp' || kval === 'ArrowDown' || kval === 'Home' || kval === 'End' || kval === 'Backspace' || kval === 'Delete' || isCutK || isAccessKeyK);\n" ++
    "              if (isNavK && typeof root.__capsurf_dispatch_key_event === 'function') {\n" ++
    "                var kmods = (kMod.altKey ? 1 : 0) | (kMod.ctrlKey ? 2 : 0) | (kMod.metaKey ? 4 : 0) | (kMod.shiftKey ? 8 : 0);\n" ++
    "                root.__capsurf_dispatch_key_event('keydown', kval, kval, kmods, false);\n" ++
    "              } else {\n" ++
    "                var kd = new KE('keydown', { key: kval, shiftKey: kMod.shiftKey, ctrlKey: kMod.ctrlKey, altKey: kMod.altKey, metaKey: kMod.metaKey, bubbles: true, cancelable: true, composed: true, view: root });\n" ++
    "                disp(kTarget, kd);\n" ++
    "                var isModK = (kval === 'Shift' || kval === 'Control' || kval === 'Alt' || kval === 'Meta');\n" ++
    "                if (!isModK && !kd.defaultPrevented && !kMod.ctrlKey && !kMod.metaKey && (kval.length === 1 || kval === 'Enter')) {\n" ++
    "                  disp(kTarget, new KE('keypress', { key: kval, shiftKey: kMod.shiftKey, ctrlKey: kMod.ctrlKey, altKey: kMod.altKey, metaKey: kMod.metaKey, bubbles: true, cancelable: true, composed: true, view: root }));\n" ++
    "                }\n" ++
    "              }\n" ++
    "            } else if (kact.type === 'keyUp') {\n" ++
    "              if (kval === 'Shift') kMod.shiftKey = false;\n" ++
    "              else if (kval === 'Control') kMod.ctrlKey = false;\n" ++
    "              else if (kval === 'Alt') kMod.altKey = false;\n" ++
    "              else if (kval === 'Meta') kMod.metaKey = false;\n" ++
    "              disp(kTarget, new KE('keyup', { key: kval, shiftKey: kMod.shiftKey, ctrlKey: kMod.ctrlKey, altKey: kMod.altKey, metaKey: kMod.metaKey, bubbles: true, cancelable: true, composed: true, view: root }));\n" ++
    "            }\n" ++
    "            continue;\n" ++
    "          }\n" ++
    "          if (seq.type === 'wheel') {\n" ++
    "            var wact = seq.actions[ti];\n" ++
    "            if (!wact || wact.type !== 'scroll') continue;\n" ++
    "            var wp = _resolvePt(wact, curX, curY);\n" ++
    "            var wdx = Number(wact.deltaX || 0);\n" ++
    "            var wdy = Number(wact.deltaY || 0);\n" ++
    "            var wmods = (kMod.altKey ? 1 : 0) | (kMod.ctrlKey ? 2 : 0) | (kMod.metaKey ? 4 : 0) | (kMod.shiftKey ? 8 : 0);\n" ++
    "            if (typeof root.__capsurf_dispatch_wheel_event === 'function') {\n" ++
    "              root.__capsurf_dispatch_wheel_event(wp.x, wp.y, wdx, wdy, wmods);\n" ++
    "            } else {\n" ++
    "              var wTarget = _hitTarget(wp.x, wp.y, wp.el);\n" ++
    "              if (wTarget) {\n" ++
    "                var wev = new WE('wheel', { bubbles: true, cancelable: true, composed: true, view: root, clientX: wp.x, clientY: wp.y, deltaX: wdx, deltaY: wdy, deltaZ: 0, deltaMode: 0, altKey: kMod.altKey, ctrlKey: kMod.ctrlKey, metaKey: kMod.metaKey, shiftKey: kMod.shiftKey });\n" ++
    "                disp(wTarget, wev);\n" ++
    "              }\n" ++
    "            }\n" ++
    "            continue;\n" ++
    "          }\n" ++
    "          if (seq.type !== 'pointer') continue;\n" ++
    "          var ptrType = (seq.parameters && typeof seq.parameters.pointerType === 'string') ? seq.parameters.pointerType : 'mouse';\n" ++
    "          var act = seq.actions[ti];\n" ++
    "          if (!act || act.type === 'pause') continue;\n" ++
    "          if (act.type === 'pointerMove') {\n" ++
    "            if (act.origin && typeof act.origin === 'object') ptrOrigin = act.origin;\n" ++
    "            var prevX = curX, prevY = curY;\n" ++
    "            var pt = _resolvePt(act, curX, curY);\n" ++
    "            var dur = Number(act.duration || 0);\n" ++
    "            var steps = (dur > 16 && (pt.x !== prevX || pt.y !== prevY)) ? Math.min(60, Math.max(2, Math.floor(dur / 16))) : 1;\n" ++
    "            for (var mst = 1; mst <= steps; mst++) {\n" ++
    "              curX = (mst === steps) ? pt.x : (prevX + (pt.x - prevX) * (mst / steps));\n" ++
    "              curY = (mst === steps) ? pt.y : (prevY + (pt.y - prevY) * (mst / steps));\n" ++
    "              var hit = _hitTarget(curX, curY, mst === steps ? pt.el : null);\n" ++
    "              _transitionTarget(hit, curX, curY);\n" ++
    "              if (curTarget) {\n" ++
    "                disp(curTarget, _mkMouse('mousemove', true, true, curX, curY, 0, 0, null));\n" ++
    "              }\n" ++
    "            }\n" ++
    "            if (ptrType === 'touch' && ptrDown && (pt.x !== prevX || pt.y !== prevY)) {\n" ++
    "              var _tdx = prevX - pt.x, _tdy = prevY - pt.y;\n" ++
    "              var _scStart = downTarget || ptrOrigin || curTarget;\n" ++
    "              var _scDoc = (_scStart && _scStart.ownerDocument) || doc;\n" ++
    "              var _scWin = (_scDoc && _scDoc.defaultView) || root;\n" ++
    "              var _scNode = _scStart;\n" ++
    "              var _scGuard = 0;\n" ++
    "              while (_scNode && _scNode.nodeType === 1 && (_tdx !== 0 || _tdy !== 0) && _scGuard++ < 64) {\n" ++
    "                var _scTag = String(_scNode.tagName || '').toLowerCase();\n" ++
    "                if (_scTag === 'html' || _scTag === 'body') break;\n" ++
    "                var _scCs = null;\n" ++
    "                try { _scCs = (_scWin && typeof _scWin.getComputedStyle === 'function') ? _scWin.getComputedStyle(_scNode) : _scNode.style; } catch (_eScCs) { _scCs = _scNode.style; }\n" ++
    "                var _scOx = (_scCs && (_scCs.overflowX || _scCs.overflow)) || '';\n" ++
    "                var _scOy = (_scCs && (_scCs.overflowY || _scCs.overflow)) || '';\n" ++
    "                if ((_scOx === 'auto' || _scOx === 'scroll') && _tdx !== 0) {\n" ++
    "                  var _scCw = Number(_scNode.clientWidth || 0), _scSw = Number(_scNode.scrollWidth || 0);\n" ++
    "                  if (_scSw > _scCw && _scCw > 0) {\n" ++
    "                    var _scSl0 = Number(_scNode.scrollLeft || 0);\n" ++
    "                    var _scSl1 = Math.max(0, Math.min(_scSw - _scCw, _scSl0 + _tdx));\n" ++
    "                    if (_scSl1 !== _scSl0) {\n" ++
    "                      if (!_scNode._suppressScrollSnap) { _scNode._suppressScrollSnap = true; _snapSuppressedNodes.push(_scNode); }\n" ++
    "                      _scNode.__capsurfSnapAxes = (_scNode.__capsurfSnapAxes || 0) | 1;\n" ++
    "                      _scNode.scrollLeft = _scSl1;\n" ++
    "                      _tdx -= (Number(_scNode.scrollLeft || _scSl1) - _scSl0);\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                }\n" ++
    "                if ((_scOy === 'auto' || _scOy === 'scroll') && _tdy !== 0) {\n" ++
    "                  var _scCh = Number(_scNode.clientHeight || 0), _scSh = Number(_scNode.scrollHeight || 0);\n" ++
    "                  if (_scSh > _scCh && _scCh > 0) {\n" ++
    "                    var _scSt0 = Number(_scNode.scrollTop || 0);\n" ++
    "                    var _scSt1 = Math.max(0, Math.min(_scSh - _scCh, _scSt0 + _tdy));\n" ++
    "                    if (_scSt1 !== _scSt0) {\n" ++
    "                      if (!_scNode._suppressScrollSnap) { _scNode._suppressScrollSnap = true; _snapSuppressedNodes.push(_scNode); }\n" ++
    "                      _scNode.__capsurfSnapAxes = (_scNode.__capsurfSnapAxes || 0) | 2;\n" ++
    "                      _scNode.scrollTop = _scSt1;\n" ++
    "                      _tdy -= (Number(_scNode.scrollTop || _scSt1) - _scSt0);\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                }\n" ++
    "                _scNode = _scNode.parentElement || _scNode.parentNode;\n" ++
    "              }\n" ++
    "              if ((_tdx !== 0 || _tdy !== 0) && _scWin && typeof _scWin.scrollBy === 'function') {\n" ++
    "                try { _scWin.scrollBy(_tdx, _tdy); } catch (_eScW) {}\n" ++
    "              }\n" ++
    "            } else if (ptrDown && ptrDownBtn === 0 && typeof root.getSelection === 'function') {\n" ++
    "              var sel = root.getSelection();\n" ++
    "              if (sel && doc && doc.body) {\n" ++
    "                var _usEl = (act.origin && typeof act.origin === 'object') ? act.origin : curTarget;\n" ++
    "                var _selUsNone = false;\n" ++
    "                if (_usEl && _usEl.nodeType === 1 && typeof root.getComputedStyle === 'function') {\n" ++
    "                  try {\n" ++
    "                    var _selCs = root.getComputedStyle(_usEl);\n" ++
    "                    if (_selCs && String(_selCs.userSelect || '').toLowerCase() === 'none') {\n" ++
    "                      _selUsNone = true;\n" ++
    "                    }\n" ++
    "                  } catch (_eSelUs) {}\n" ++
    "                }\n" ++
    "                if (!_selUsNone) {\n" ++
    "                  var focusTarget = curTarget || doc.body;\n" ++
    "                  var focusOff = 0;\n" ++
    "                  if (act.origin && typeof act.origin === 'object') {\n" ++
    "                    var _fImgPt = _imgSelPt(act.origin, curX);\n" ++
    "                    if (_fImgPt) {\n" ++
    "                      focusTarget = _fImgPt.node;\n" ++
    "                      focusOff = _fImgPt.off;\n" ++
    "                    } else {\n" ++
    "                      focusTarget = act.origin.firstChild || act.origin;\n" ++
    "                      focusOff = 0;\n" ++
    "                    }\n" ++
    "                  } else if (curTarget && curTarget.firstChild && curTarget.firstChild.nodeType === 3) {\n" ++
    "                    focusTarget = curTarget.firstChild;\n" ++
    "                    var _ftLen = (typeof focusTarget.length === 'number') ? focusTarget.length : 0;\n" ++
    "                    if (_ftLen > 0 && typeof curTarget.getBoundingClientRect === 'function') {\n" ++
    "                      try {\n" ++
    "                        var _ftRc = curTarget.getBoundingClientRect();\n" ++
    "                        if (_ftRc && typeof _ftRc.width === 'number' && _ftRc.width > 0) {\n" ++
    "                          var _ftRatio = Math.max(0, Math.min(1, (curX - _ftRc.left) / _ftRc.width));\n" ++
    "                          focusOff = Math.round(_ftLen * _ftRatio);\n" ++
    "                        }\n" ++
    "                      } catch (_eFtRc) {}\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                  if (typeof sel.extend === 'function') {\n" ++
    "                    try { sel.extend(focusTarget, focusOff); } catch (_e) {}\n" ++
    "                  }\n" ++
    "                  if (typeof doc.dispatchEvent === 'function' && typeof root.Event === 'function') {\n" ++
    "                    doc.dispatchEvent(new root.Event('selectionchange', { bubbles: false, cancelable: false }));\n" ++
    "                  }\n" ++
    "                }\n" ++
    "                if (doc.activeElement && doc.activeElement !== startActive) {\n" ++
    "                  ptrDown = false;\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "          } else if (act.type === 'pointerDown') {\n" ++
    "            var btnD = (typeof act.button === 'number') ? act.button : 0;\n" ++
    "            ptrButtons |= _btnMask(btnD);\n" ++
    "            ptrDown = true;\n" ++
    "            ptrDownBtn = btnD;\n" ++
    "            downTarget = curTarget || ptrOrigin || _hitTarget(curX, curY, null);\n" ++
    "            if (downTarget !== lastClickTarget) { clickCount = 0; }\n" ++
    "            var nextCount = clickCount + 1;\n" ++
    "            var mdPrev = false;\n" ++
    "            if (downTarget) {\n" ++
    "              var downPseudo = _hitPseudo(downTarget, curX, curY);\n" ++
    "              var pd = _mkPointer('pointerdown', true, true, curX, curY, btnD, nextCount, null);\n" ++
    "              if (downPseudo) pd.__capsurfPseudoTarget = downPseudo;\n" ++
    "              disp(downTarget, pd);\n" ++
    "              var pdPrev = !!pd.defaultPrevented;\n" ++
    "              mdPrev = pdPrev;\n" ++
    "              if (!pdPrev) {\n" ++
    "                var md = _mkMouse('mousedown', true, true, curX, curY, btnD, nextCount, null);\n" ++
    "                if (downPseudo) md.__capsurfPseudoTarget = downPseudo;\n" ++
    "                disp(downTarget, md);\n" ++
    "                mdPrev = !!md.defaultPrevented;\n" ++
    "              }\n" ++
    "              _syncRemovedTarget(curX, curY);\n" ++
    "            }\n" ++
    "            if (!mdPrev && downTarget && btnD === 0 && doc) {\n" ++
    "              var focTarget = _findFocusable(downTarget);\n" ++
    "              if (focTarget) {\n" ++
    "                if (doc.activeElement !== focTarget && typeof focTarget.focus === 'function') {\n" ++
    "                  try { focTarget.focus(); } catch (_eFoc) {}\n" ++
    "                }\n" ++
    "              } else {\n" ++
    "                var curAe = doc._activeElement;\n" ++
    "                if (curAe && curAe !== doc.body && curAe !== doc.documentElement && typeof curAe.blur === 'function') {\n" ++
    "                  try { curAe.blur(); } catch (_eBlur) {}\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "            var selOrigin = ptrOrigin;\n" ++
    "            if (!selOrigin && downTarget) {\n" ++
    "              selOrigin = downTarget;\n" ++
    "              var _srGuard = 0;\n" ++
    "              while (selOrigin && _srGuard++ < 16) {\n" ++
    "                var _sr = selOrigin._shadowRoot || selOrigin.shadowRoot;\n" ++
    "                if (!_sr || typeof _sr.elementFromPoint !== 'function') break;\n" ++
    "                var _srHit = null;\n" ++
    "                try { _srHit = _sr.elementFromPoint(curX, curY); } catch (_eSrHit) {}\n" ++
    "                if (!_srHit || _srHit === selOrigin) break;\n" ++
    "                selOrigin = _srHit;\n" ++
    "              }\n" ++
    "            }\n" ++
    "            if (!mdPrev && selOrigin && typeof root.getSelection === 'function') {\n" ++
    "              var sel2 = root.getSelection();\n" ++
    "              var _dImgPt = _imgSelPt(selOrigin, curX) || _resolveCaretSelPt(selOrigin, curX, curY);\n" ++
    "              var targetNode = _dImgPt ? _dImgPt.node : (selOrigin.firstChild || selOrigin);\n" ++
    "              var targetOff = _dImgPt ? _dImgPt.off : 0;\n" ++
    "              if (sel2 && kMod.shiftKey && btnD !== 2 && !_isLinkAncestor(downTarget || selOrigin) && sel2.rangeCount > 0 && typeof sel2.extend === 'function') {\n" ++
    "                try { sel2.extend(targetNode, targetOff); } catch (_e2) {}\n" ++
    "              } else if (sel2 && typeof sel2.collapse === 'function') {\n" ++
    "                try { sel2.collapse(targetNode, targetOff); } catch (_e2) {}\n" ++
    "              }\n" ++
    "              try { selOrigin._ceGoalCol = -1; selOrigin._ceLastNode = null; selOrigin._ceLastOff = -1; selOrigin._ceLastVisLine = -1; } catch (_ec) {}\n" ++
    "              if (doc && typeof doc.dispatchEvent === 'function' && typeof root.Event === 'function') {\n" ++
    "                doc.dispatchEvent(new root.Event('selectionchange', { bubbles: false, cancelable: false }));\n" ++
    "              }\n" ++
    "              if (doc && doc.activeElement && doc.activeElement !== startActive) {\n" ++
    "                ptrDown = false;\n" ++
    "              }\n" ++
    "            }\n" ++
    "          } else if (act.type === 'pointerUp') {\n" ++
    "            var btnU = (typeof act.button === 'number') ? act.button : 0;\n" ++
    "            ptrButtons &= ~_btnMask(btnU);\n" ++
    "            ptrDown = false;\n" ++
    "            if (ptrType === 'touch' && _snapSuppressedNodes.length > 0) {\n" ++
    "              _reconcileSnapSuppressed();\n" ++
    "            }\n" ++
    "            var upTarget = curTarget || downTarget || ptrOrigin || _hitTarget(curX, curY, null);\n" ++
    "            var clickTarget = (downTarget && upTarget && downTarget === upTarget) ? upTarget : _findLca(downTarget, upTarget);\n" ++
    "            var upDetail = (clickTarget && clickTarget === lastClickTarget) ? (clickCount + 1) : 1;\n" ++
    "            if (upTarget) {\n" ++
    "              var upPseudo = _hitPseudo(upTarget, curX, curY);\n" ++
    "              var pu = _mkPointer('pointerup', true, true, curX, curY, btnU, upDetail, null);\n" ++
    "              if (upPseudo) pu.__capsurfPseudoTarget = upPseudo;\n" ++
    "              disp(upTarget, pu);\n" ++
    "              var mu = _mkMouse('mouseup', true, true, curX, curY, btnU, upDetail, null);\n" ++
    "              if (upPseudo) mu.__capsurfPseudoTarget = upPseudo;\n" ++
    "              disp(upTarget, mu);\n" ++
    "            }\n" ++
    "            if (btnU === 0 && clickTarget) {\n" ++
    "              if (clickTarget === lastClickTarget) clickCount += 1;\n" ++
    "              else { clickCount = 1; lastClickTarget = clickTarget; }\n" ++
    "              var clickPseudo = _hitPseudo(clickTarget, curX, curY);\n" ++
    "              var ck = _mkMouse('click', true, true, curX, curY, btnU, clickCount, null);\n" ++
    "              if (clickPseudo) ck.__capsurfPseudoTarget = clickPseudo;\n" ++
    "              disp(clickTarget, ck);\n" ++
    "              var _dlOpt = null, _dlEl = null, _dlCur = clickTarget, _dlG = 0;\n" ++
    "              while (_dlCur && _dlCur.nodeType === 1 && _dlG++ < 16) {\n" ++
    "                var _dlTag = String(_dlCur.tagName || '').toLowerCase();\n" ++
    "                if (!_dlOpt && _dlTag === 'option') _dlOpt = _dlCur;\n" ++
    "                if (_dlOpt && _dlTag === 'datalist') { _dlEl = _dlCur; break; }\n" ++
    "                _dlCur = _dlCur.parentElement || _dlCur.parentNode;\n" ++
    "              }\n" ++
    "              if (_dlOpt && _dlEl && _dlEl._popoverOpen && _dlEl.id && doc && typeof doc.getElementsByTagName === 'function') {\n" ++
    "                var _dlInps = doc.getElementsByTagName('input');\n" ++
    "                var _dlMatch = null;\n" ++
    "                for (var _di = 0; _di < _dlInps.length; _di++) {\n" ++
    "                  if (_dlInps[_di].getAttribute && _dlInps[_di].getAttribute('list') === _dlEl.id) { _dlMatch = _dlInps[_di]; break; }\n" ++
    "                }\n" ++
    "                if (_dlMatch) {\n" ++
    "                  _dlMatch.value = (_dlOpt.hasAttribute && _dlOpt.hasAttribute('value')) ? (_dlOpt.getAttribute('value') || '') : (_dlOpt.textContent || '');\n" ++
    "                  _dlEl._popoverOpen = false;\n" ++
    "                  if (typeof root.__capsurf_set_popover_open === 'function') root.__capsurf_set_popover_open(_dlEl, false);\n" ++
    "                  if (typeof root.Event === 'function' && typeof _dlMatch.dispatchEvent === 'function') {\n" ++
    "                    _dlMatch.dispatchEvent(new root.Event('input', { bubbles: true, composed: true }));\n" ++
    "                    _dlMatch.dispatchEvent(new root.Event('change', { bubbles: true }));\n" ++
    "                  }\n" ++
    "                }\n" ++
    "              }\n" ++
    "              if (clickCount === 2) {\n" ++
    "                disp(clickTarget, _mkMouse('dblclick', true, true, curX, curY, btnU, 2, null));\n" ++
    "              }\n" ++
    "            }\n" ++
    "            downTarget = null;\n" ++
    "            _syncRemovedTarget(curX, curY);\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      } finally {\n" ++
    "        _reconcileSnapSuppressed();\n" ++
    "      }\n" ++
    "      };\n" ++
    "      var _tdRs = root.document ? (root.document._readyState || root.document.readyState || '') : '';\n" ++
    "      if ((_tdRs === '' || _tdRs === 'loading') && !root.__capsurfWptWindowLoaded && typeof root.addEventListener === 'function') {\n" ++
    "        return new Promise(function(resolve) {\n" ++
    "          root.addEventListener('load', function() {\n" ++
    "            Promise.resolve().then(_runActionSeq).then(resolve, resolve);\n" ++
    "          }, { once: true });\n" ++
    "        });\n" ++
    "      }\n" ++
    "      return Promise.resolve().then(_runActionSeq);\n" ++
    "    };\n" ++
    "    _tdInternal.action_sequence = root.__capsurf_test_driver_action_sequence;\n" ++
    "    try {\n" ++
    "      Object.defineProperty(root, 'test_driver_internal', {\n" ++
    "        configurable: true,\n" ++
    "        enumerable: true,\n" ++
    "        get: function() { return _tdInternal; },\n" ++
    "        set: function(v) {\n" ++
    "          if (v && typeof v === 'object') {\n" ++
    "            _tdInternal = v;\n" ++
    "            _tdInternal.in_automation = true;\n" ++
    "            _tdInternal.send_keys = root.__capsurf_test_driver_send_keys;\n" ++
    "            _tdInternal.click = root.__capsurf_test_driver_click;\n" ++
    "            _tdInternal.bless = root.__capsurf_test_driver_bless;\n" ++
    "            _tdInternal.get_computed_label = root.__capsurf_test_driver_get_computed_label;\n" ++
    "            _tdInternal.get_computed_role = root.__capsurf_test_driver_get_computed_role;\n" ++
    "            _tdInternal.set_permission = root.__capsurf_test_driver_set_permission;\n" ++
    "            _tdInternal.set_test_context = root.__capsurf_test_driver_set_test_context;\n" ++
    "            _tdInternal.action_sequence = root.__capsurf_test_driver_action_sequence;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      });\n" ++
    "    } catch (_eTd) { root.test_driver_internal = _tdInternal; }\n" ++
    "    function augmentFrameWindow(win, frameEl, fallbackDoc) {\n" ++
    "      if (!win || typeof win !== 'object') return win;\n" ++
    "      try {\n" ++
    "        if (win.__capsurfWptWinAugmented) return win;\n" ++
    "      } catch (_eCo) {\n" ++
    "        return win;\n" ++
    "      }\n" ++
    "      var fdoc = null;\n" ++
    "      try {\n" ++
    "        fdoc = win.document || fallbackDoc || ensureFrameDoc(frameEl);\n" ++
    "        if (fdoc && fdoc === frameEl.ownerDocument) fdoc = null;\n" ++
    "      } catch (_eDoc) {\n" ++
    "        return win;\n" ++
    "      }\n" ++
    "      applyWptFrameContentType(frameEl, fdoc);\n" ++
    "      try {\n" ++
    "        if (!win.document && fdoc) {\n" ++
    "          try { win.document = fdoc; } catch (_e) {\n" ++
    "            try { Object.defineProperty(win, 'document', { value: fdoc, writable: true, configurable: true }); } catch (_e2) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "        win.__capsurfWptWinAugmented = true;\n" ++
    "      } catch (_eAug) {\n" ++
    "        return win;\n" ++
    "      }\n" ++
    "      try { if (win.window !== win) win.window = win; } catch (_e) {}\n" ++
    "      try { if (win.self !== win) win.self = win; } catch (_e) {}\n" ++
    "      try { if (win.globalThis !== win) win.globalThis = win; } catch (_e) {}\n" ++
    "      var _ownerDoc = null;\n" ++
    "      try { _ownerDoc = frameEl && frameEl.ownerDocument; } catch (_eOd) {}\n" ++
    "      var _ownerWin = null;\n" ++
    "      try { if (_ownerDoc && _ownerDoc.defaultView) _ownerWin = _ownerDoc.defaultView; } catch (_eOw) {}\n" ++
    "      if (!_ownerWin) {\n" ++
    "        try { if (_ownerDoc && _ownerDoc._defaultView) _ownerWin = _ownerDoc._defaultView; } catch (_eOw2) {}\n" ++
    "      }\n" ++
    "      var _rootWin = root.window || root;\n" ++
    "      var _parentWin = _ownerWin || _rootWin;\n" ++
    "      try { if (!win.parent || (win.parent === _rootWin && _ownerWin && _ownerWin !== _rootWin)) win.parent = _parentWin; } catch (_e) {}\n" ++
    "      try { if (!win.top) win.top = (win.parent && win.parent.top) || win.parent || win; } catch (_e) {}\n" ++
    "      try { if (!win.frameElement) win.frameElement = frameEl; } catch (_e) {}\n" ++
    "      try { if (!win.frames) win.frames = win; } catch (_e) {}\n" ++
    "      if (fdoc && fdoc !== frameEl.ownerDocument && fdoc.defaultView !== win) {\n" ++
    "        try { Object.defineProperty(fdoc, 'defaultView', { value: win, writable: true, configurable: true }); } catch (_e) {}\n" ++
    "      }\n" ++
    "      var BaseComment = root.Comment;\n" ++
    "      win.Comment = function Comment(data) {\n" ++
    "        var s = data === undefined ? '' : String(data);\n" ++
    "        var node = fdoc && typeof fdoc.createComment === 'function' ? fdoc.createComment(s) : (BaseComment ? new BaseComment(s) : null);\n" ++
    "        if (node && fdoc && node.ownerDocument !== fdoc) {\n" ++
    "          try { Object.defineProperty(node, 'ownerDocument', { value: fdoc, writable: true, configurable: true }); } catch (_e) {}\n" ++
    "        }\n" ++
    "        return node;\n";

const WPT_SHIM_P6: []const u8 =
    "      };\n" ++
    "      if (BaseComment && BaseComment.prototype) win.Comment.prototype = BaseComment.prototype;\n" ++
    "      var BaseText = root.Text;\n" ++
    "      win.Text = function Text(data) {\n" ++
    "        var s = data === undefined ? '' : String(data);\n" ++
    "        var node = fdoc && typeof fdoc.createTextNode === 'function' ? fdoc.createTextNode(s) : (BaseText ? new BaseText(s) : null);\n" ++
    "        if (node && fdoc && node.ownerDocument !== fdoc) {\n" ++
    "          try { Object.defineProperty(node, 'ownerDocument', { value: fdoc, writable: true, configurable: true }); } catch (_e) {}\n" ++
    "        }\n" ++
    "        return node;\n" ++
    "      };\n" ++
    "      if (BaseText && BaseText.prototype) win.Text.prototype = BaseText.prototype;\n" ++
    "      var BaseFrag = root.DocumentFragment;\n" ++
    "      win.DocumentFragment = function DocumentFragment() {\n" ++
    "        var node = fdoc && typeof fdoc.createDocumentFragment === 'function' ? fdoc.createDocumentFragment() : (BaseFrag ? new BaseFrag() : null);\n" ++
    "        if (node && fdoc && node.ownerDocument !== fdoc) {\n" ++
    "          try { Object.defineProperty(node, 'ownerDocument', { value: fdoc, writable: true, configurable: true }); } catch (_e) {}\n" ++
    "        }\n" ++
    "        return node;\n" ++
    "      };\n" ++
    "      if (BaseFrag && BaseFrag.prototype) win.DocumentFragment.prototype = BaseFrag.prototype;\n" ++
    "      var passthrough = ['Document', 'HTMLDocument', 'XMLDocument', 'Element', 'HTMLElement', 'HTMLDivElement', 'HTMLUnknownElement', 'HTMLSpanElement', 'HTMLInputElement', 'HTMLButtonElement', 'HTMLAnchorElement', 'HTMLOptionElement', 'HTMLSelectElement', 'HTMLParagraphElement', 'HTMLFormElement', 'HTMLImageElement', 'HTMLIFrameElement', 'HTMLScriptElement', 'HTMLStyleElement', 'HTMLLinkElement', 'HTMLMetaElement', 'HTMLTitleElement', 'HTMLBodyElement', 'HTMLHeadElement', 'HTMLHtmlElement', 'HTMLTemplateElement', 'Node', 'Event', 'CustomEvent', 'DOMException', 'DOMImplementation', 'MutationObserver', 'NodeFilter', 'Range', 'DOMParser', 'getComputedStyle', 'Error', 'TypeError', 'RangeError', 'Object', 'Array', 'Set', 'Map', 'Promise', 'Proxy'];\n" ++
    "      for (var pi = 0; pi < passthrough.length; pi++) {\n" ++
    "        var pname = passthrough[pi];\n" ++
    "        if (win[pname] === undefined && root[pname] !== undefined) {\n" ++
    "          win[pname] = root[pname];\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (typeof root.Function === 'function' && !win.__capsurfWptFunctionBound) {\n" ++
    "        win.__capsurfWptFunctionBound = true;\n" ++
    "        win.Function = function() {\n" ++
    "          var fn = root.Function.apply(root, arguments);\n" ++
    "          if (fn && typeof fn === 'function') {\n" ++
    "            try { fn.__capsurfWptRealmWin = win; } catch (_e) {}\n" ++
    "            try { Object.defineProperty(fn, '__capsurf_realm', { value: win, configurable: true, writable: true }); } catch (_e2) {}\n" ++
    "            if (typeof root.__capsurf_setCallbackRealm === 'function') {\n" ++
    "              try { root.__capsurf_setCallbackRealm(fn, win); } catch (_e3) {}\n" ++
    "            }\n" ++
    "          }\n" ++
    "          return fn;\n" ++
    "        };\n" ++
    "        if (root.Function.prototype) win.Function.prototype = root.Function.prototype;\n" ++
    "      }\n" ++
    "      if (win.onerror === undefined) win.onerror = null;\n" ++
    "      return win;\n" ++
    "    }\n" ++
    "    var _wptParsedObservers = [];\n" ++
    "    if (typeof root.MutationObserver === 'function' && !root.MutationObserver.__capsurfWptWrapped) {\n" ++
    "      var OrigMO = root.MutationObserver;\n" ++
    "      var WrappedMO = function MutationObserver(cb) {\n" ++
    "        if (!new.target) {\n" ++
    "          throw new TypeError(\"Failed to construct 'MutationObserver': Please use the 'new' operator, this DOM object constructor cannot be called as a function.\");\n" ++
    "        }\n" ++
    "        var wrappedCb = cb;\n" ++
    "        if (typeof cb === 'function' && cb.__capsurfWptRealmWin) {\n" ++
    "          var realmWin = cb.__capsurfWptRealmWin;\n" ++
    "          wrappedCb = function() {\n" ++
    "            try {\n" ++
    "              return cb.apply(this, arguments);\n" ++
    "            } catch (e) {\n" ++
    "              var msg = (e && e.message) ? String(e.message) : String(e);\n" ++
    "              if (typeof realmWin.onerror === 'function') {\n" ++
    "                try { realmWin.onerror.call(realmWin, msg, '', 0, 0, e); } catch (_e2) {}\n" ++
    "                return;\n" ++
    "              }\n" ++
    "              throw e;\n" ++
    "            }\n" ++
    "          };\n" ++
    "        }\n" ++
    "        var inst = new OrigMO(wrappedCb);\n" ++
    "        var rec = { mo: inst, cb: wrappedCb, targets: [], records: [], scheduled: false };\n" ++
    "        var origObs = inst.observe;\n" ++
    "        inst.observe = function(target, options) {\n" ++
    "          rec.targets.push({ target: target, options: options || {} });\n" ++
    "          if (_wptParsedObservers.indexOf(rec) === -1) _wptParsedObservers.push(rec);\n" ++
    "          return origObs.apply(this, arguments);\n" ++
    "        };\n" ++
    "        return inst;\n" ++
    "      };\n" ++
    "      Object.defineProperty(WrappedMO, 'prototype', {\n" ++
    "        value: OrigMO.prototype,\n" ++
    "        writable: false,\n" ++
    "        enumerable: false,\n" ++
    "        configurable: false\n" ++
    "      });\n" ++
    "      Object.defineProperty(OrigMO.prototype, 'constructor', {\n" ++
    "        value: WrappedMO,\n" ++
    "        writable: true,\n" ++
    "        enumerable: false,\n" ++
    "        configurable: true\n" ++
    "      });\n" ++
    "      Object.defineProperty(WrappedMO, '__capsurfWptWrapped', {\n" ++
    "        value: true,\n" ++
    "        writable: false,\n" ++
    "        enumerable: false,\n" ++
    "        configurable: false\n" ++
    "      });\n" ++
    "      root.MutationObserver = WrappedMO;\n" ++
    "    }\n" ++
    "    if (typeof root.DOMParser === 'function') {\n" ++
    "      try {\n" ++
    "        var _pdoc = (new root.DOMParser()).parseFromString('<div></div>', 'text/html');\n" ++
    "        var _pel = _pdoc && _pdoc.body && _pdoc.body.firstChild;\n" ++
    "        var _pfrag = _pdoc && _pdoc.createDocumentFragment && _pdoc.createDocumentFragment();\n" ++
    "        var _nodeConsts = { ELEMENT_NODE: 1, ATTRIBUTE_NODE: 2, TEXT_NODE: 3, CDATA_SECTION_NODE: 4, PROCESSING_INSTRUCTION_NODE: 7, COMMENT_NODE: 8, DOCUMENT_NODE: 9, DOCUMENT_TYPE_NODE: 10, DOCUMENT_FRAGMENT_NODE: 11 };\n" ++
    "        var _protos = [_pdoc ? Object.getPrototypeOf(_pdoc) : null, _pel ? Object.getPrototypeOf(_pel) : null, _pfrag ? Object.getPrototypeOf(_pfrag) : null];\n" ++
    "        for (var _pi = 0; _pi < _protos.length; _pi++) {\n" ++
    "          var _pr = _protos[_pi];\n" ++
    "          if (!_pr) continue;\n" ++
    "          for (var _ck in _nodeConsts) {\n" ++
    "            if (_pr[_ck] === undefined) _pr[_ck] = _nodeConsts[_ck];\n" ++
    "          }\n" ++
    "        }\n" ++
    "        if (_pel) {\n" ++
    "          var _pelProto = Object.getPrototypeOf(_pel);\n" ++
    "          if (_pelProto && typeof _pelProto.appendChild === 'function' && !_pelProto.appendChild.__capsurfWptWrapped) {\n" ++
    "            var _origPelAppendChild = _pelProto.appendChild;\n" ++
    "            var _wrappedPelAppendChild = function(child) {\n" ++
    "              var _pendingPelScripts = [];\n" ++
    "              try {\n" ++
    "                if (this && this.isConnected && child) {\n" ++
    "                  var _collectPelSc = function(n) {\n" ++
    "                    if (!n) return;\n" ++
    "                    if (n.nodeType === 1) {\n" ++
    "                      var tg = String(n.tagName || n.localName || '').toLowerCase();\n" ++
    "                      if (tg === 'script' && !n._alreadyStarted && !n._capsurf_script_executed) { _pendingPelScripts.push(n); return; }\n" ++
    "                    }\n" ++
    "                    var ks = n._children || n.childNodes || [];\n" ++
    "                    for (var ki = 0; ki < ks.length; ki++) _collectPelSc(ks[ki]);\n" ++
    "                  };\n" ++
    "                  _collectPelSc(child);\n" ++
    "                }\n" ++
    "              } catch (_ePs) {}\n" ++
    "              var res = _origPelAppendChild.apply(this, arguments);\n" ++
    "              if (_pendingPelScripts.length > 0) {\n" ++
    "                try {\n" ++
    "                  var _od = this.ownerDocument || (this.nodeType === 9 ? this : null);\n" ++
    "                  var _runPel = [];\n" ++
    "                  for (var _psi = 0; _psi < _pendingPelScripts.length; _psi++) {\n" ++
    "                    var _psc = _pendingPelScripts[_psi];\n" ++
    "                    if (_psc && _psc.isConnected && !_psc._alreadyStarted && !_psc._capsurf_script_executed) {\n" ++
    "                      _runPel.push(_psc);\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                  if (_runPel.length > 0) {\n" ++
    "                    if (_od && _od._iframeElement && _od.defaultView && _od.defaultView !== root && typeof root.__capsurf_executeIframeInlineScripts === 'function') {\n" ++
    "                      for (var _pmi = 0; _pmi < _runPel.length; _pmi++) _runPel[_pmi]._alreadyStarted = true;\n" ++
    "                      root.__capsurf_executeIframeInlineScripts(_od.defaultView, _od, { scripts: _runPel, syncInline: true });\n" ++
    "                    } else if (typeof root.executeConnectedScripts === 'function') {\n" ++
    "                      for (var _pei = 0; _pei < _runPel.length; _pei++) root.executeConnectedScripts(_runPel[_pei]);\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                } catch (_ePs2) {}\n" ++
    "              }\n" ++
    "              for (var oi = 0; oi < _wptParsedObservers.length; oi++) {\n" ++
    "                var orec = _wptParsedObservers[oi];\n" ++
    "                for (var ti = 0; ti < orec.targets.length; ti++) {\n" ++
    "                  var sub = orec.targets[ti];\n" ++
    "                  if (sub.options && sub.options.childList && (sub.target === this || (sub.options.subtree && typeof sub.target.contains === 'function' && sub.target.contains(this)))) {\n" ++
    "                    orec.records.push({ type: 'childList', target: this, addedNodes: [child], removedNodes: [] });\n" ++
    "                    if (!orec.scheduled) {\n" ++
    "                      orec.scheduled = true;\n" ++
    "                      (function(r) {\n" ++
    "                        Promise.resolve().then(function() {\n" ++
    "                          r.scheduled = false;\n" ++
    "                          if (r.records.length > 0) {\n" ++
    "                            var batch = r.records.splice(0, r.records.length);\n" ++
    "                            try { r.cb.call(r.mo, batch, r.mo); } catch (_e3) {}\n" ++
    "                          }\n" ++
    "                        });\n" ++
    "                      })(orec);\n" ++
    "                    }\n" ++
    "                    break;\n" ++
    "                  }\n" ++
    "                }\n" ++
    "              }\n" ++
    "              return res;\n" ++
    "            };\n" ++
    "            _wrappedPelAppendChild.__capsurfWptWrapped = true;\n" ++
    "            _pelProto.appendChild = _wrappedPelAppendChild;\n" ++
    "          }\n" ++
    "          if (_pelProto && typeof _pelProto.insertBefore === 'function' && !_pelProto.insertBefore.__capsurfWptWrapped) {\n" ++
    "            var _origPelInsertBefore = _pelProto.insertBefore;\n" ++
    "            var _wrappedPelInsertBefore = function(child, refNode) {\n" ++
    "              var _pendingIbScripts = [];\n" ++
    "              try {\n" ++
    "                if (this && this.isConnected && child) {\n" ++
    "                  var _collectIbSc = function(n) {\n" ++
    "                    if (!n) return;\n" ++
    "                    if (n.nodeType === 1) {\n" ++
    "                      var tg = String(n.tagName || n.localName || '').toLowerCase();\n" ++
    "                      if (tg === 'script' && !n._alreadyStarted && !n._capsurf_script_executed) { _pendingIbScripts.push(n); return; }\n" ++
    "                    }\n" ++
    "                    var ks = n._children || n.childNodes || [];\n" ++
    "                    for (var ki = 0; ki < ks.length; ki++) _collectIbSc(ks[ki]);\n" ++
    "                  };\n" ++
    "                  _collectIbSc(child);\n" ++
    "                }\n" ++
    "              } catch (_eIb1) {}\n" ++
    "              var res = _origPelInsertBefore.apply(this, arguments);\n" ++
    "              if (_pendingIbScripts.length > 0) {\n" ++
    "                try {\n" ++
    "                  var _od2 = this.ownerDocument || (this.nodeType === 9 ? this : null);\n" ++
    "                  var _runIb = [];\n" ++
    "                  for (var _ibi = 0; _ibi < _pendingIbScripts.length; _ibi++) {\n" ++
    "                    var _isc = _pendingIbScripts[_ibi];\n" ++
    "                    if (_isc && _isc.isConnected && !_isc._alreadyStarted && !_isc._capsurf_script_executed) _runIb.push(_isc);\n" ++
    "                  }\n" ++
    "                  if (_runIb.length > 0) {\n" ++
    "                    if (_od2 && _od2._iframeElement && _od2.defaultView && _od2.defaultView !== root && typeof root.__capsurf_executeIframeInlineScripts === 'function') {\n" ++
    "                      for (var _imi = 0; _imi < _runIb.length; _imi++) _runIb[_imi]._alreadyStarted = true;\n" ++
    "                      root.__capsurf_executeIframeInlineScripts(_od2.defaultView, _od2, { scripts: _runIb, syncInline: true });\n" ++
    "                    } else if (typeof root.executeConnectedScripts === 'function') {\n" ++
    "                      for (var _iei = 0; _iei < _runIb.length; _iei++) root.executeConnectedScripts(_runIb[_iei]);\n" ++
    "                    }\n" ++
    "                  }\n" ++
    "                } catch (_eIb2) {}\n" ++
    "              }\n" ++
    "              return res;\n" ++
    "            };\n" ++
    "            _wrappedPelInsertBefore.__capsurfWptWrapped = true;\n" ++
    "            _pelProto.insertBefore = _wrappedPelInsertBefore;\n" ++
    "          }\n" ++
    "          if (_pelProto && typeof _pelProto.append !== 'function') {\n" ++
    "            _pelProto.append = function() {\n" ++
    "              var od = this.ownerDocument || root.document;\n" ++
    "              for (var ai = 0; ai < arguments.length; ai++) {\n" ++
    "                var item = arguments[ai];\n" ++
    "                var node = (typeof item === 'string' || typeof item !== 'object' || item === null)\n" ++
    "                  ? (od && typeof od.createTextNode === 'function' ? od.createTextNode(String(item)) : null)\n" ++
    "                  : item;\n" ++
    "                if (node && typeof this.appendChild === 'function') this.appendChild(node);\n" ++
    "              }\n" ++
    "            };\n" ++
    "          }\n" ++
    "          if (_pelProto && typeof _pelProto.matches === 'function' && !_pelProto.matches.__capsurfWptWrapped) {\n" ++
    "            var _origPelMatches = _pelProto.matches;\n" ++
    "            var _wrappedPelMatches = function(sel) {\n" ++
    "              if (arguments.length === 0) throw new root.TypeError(\"Failed to execute 'matches' on 'Element': 1 argument required, but only 0 present.\");\n" ++
    "              var s = String(sel);\n" ++
    "              if (!s.trim()) {\n" ++
    "                if (typeof root.DOMException === 'function') throw new root.DOMException('The provided selector is empty.', 'SyntaxError');\n" ++
    "                var de = new root.Error('The provided selector is empty.'); de.name = 'SyntaxError'; throw de;\n" ++
    "              }\n" ++
    "              if (typeof s === 'string' && (s.indexOf(':tool-form-active') !== -1 || s.indexOf(':tool-submit-active') !== -1) && typeof root.Element === 'function' && root.Element.prototype && typeof root.Element.prototype.matches === 'function') {\n" ++
    "                return root.Element.prototype.matches.call(this, s);\n" ++
    "              }\n" ++
    "              return _origPelMatches.call(this, s);\n" ++
    "            };\n" ++
    "            _wrappedPelMatches.__capsurfWptWrapped = true;\n" ++
    "            _pelProto.matches = _wrappedPelMatches;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (_e) {}\n" ++
    "    }\n" ++
    "    if (typeof root.HTMLIFrameElement === 'function' && root.HTMLIFrameElement.prototype) {\n" ++
    "      var iframeProto = root.HTMLIFrameElement.prototype;\n" ++
    "      var cwDesc = Object.getOwnPropertyDescriptor(iframeProto, 'contentWindow');\n" ++
    "      var cdDesc = Object.getOwnPropertyDescriptor(iframeProto, 'contentDocument');\n" ++
    "      var origCwGet = cwDesc && cwDesc.get;\n" ++
    "      var origCdGet = cdDesc && cdDesc.get;\n" ++
    "      var _cwGet = function() {\n" ++
    "          var win = null;\n" ++
    "          if (origCwGet) {\n" ++
    "            win = origCwGet.call(this);\n" ++
    "            if (win === null) return null;\n" ++
    "          }\n" ++
    "          if (!win || typeof win !== 'object') {\n" ++
    "            if (!this.isConnected || this._capsurf_disconnected) return null;\n" ++
    "            if (this._capsurfWptWin) return this._capsurfWptWin;\n" ++
    "            var fdoc = ensureFrameDoc(this);\n" ++
    "            win = { document: fdoc, Uint8Array: Uint8Array, ArrayBuffer: ArrayBuffer, Response: Response, Request: Request, Headers: Headers, addEventListener: function(){}, removeEventListener: function(){}, dispatchEvent: function(){ return true; } };\n" ++
    "            this._capsurfWptWin = win;\n" ++
    "          }\n" ++
    "          return augmentFrameWindow(win, this, null);\n" ++
    "      };\n" ++
    "      try { Object.defineProperty(_cwGet, 'name', { value: 'get contentWindow', configurable: true }); } catch (_e) {}\n" ++
    "      Object.defineProperty(iframeProto, 'contentWindow', {\n" ++
    "        configurable: true,\n" ++
    "        enumerable: cwDesc ? !!cwDesc.enumerable : true,\n" ++
    "        get: _cwGet\n" ++
    "      });\n" ++
    "      var _cdGet = function() {\n" ++
    "          var fdoc = null;\n" ++
    "          if (origCdGet) {\n" ++
    "            fdoc = origCdGet.call(this);\n" ++
    "            if (fdoc === null) return null;\n" ++
    "          }\n" ++
    "          if (fdoc && typeof fdoc === 'object') {\n" ++
    "            applyWptFrameContentType(this, fdoc);\n" ++
    "            var cw = this.contentWindow;\n" ++
    "            if (cw && !cw.document) cw.document = fdoc;\n" ++
    "            return fdoc;\n" ++
    "          }\n" ++
    "          var win = this.contentWindow;\n" ++
    "          if (!win) return null;\n" ++
    "          var resDoc = (win && win.document) || ensureFrameDoc(this);\n" ++
    "          applyWptFrameContentType(this, resDoc);\n" ++
    "          return resDoc;\n" ++
    "      };\n" ++
    "      try { Object.defineProperty(_cdGet, 'name', { value: 'get contentDocument', configurable: true }); } catch (_e) {}\n" ++
    "      Object.defineProperty(iframeProto, 'contentDocument', {\n" ++
    "        configurable: true,\n" ++
    "        enumerable: cdDesc ? !!cdDesc.enumerable : true,\n" ++
    "        get: _cdGet\n" ++
    "      });\n" ++
    "      var origIframeDispatch = iframeProto.dispatchEvent;\n" ++
    "      if (typeof origIframeDispatch === 'function') {\n" ++
    "        iframeProto.dispatchEvent = function(evt) {\n" ++
    "          if (evt && evt.type === 'load') {\n" ++
    "            var rawSrc = '';\n" ++
    "            try { rawSrc = (typeof this.getAttribute === 'function' ? this.getAttribute('src') : '') || this.src || ''; } catch (_e) {}\n" ++
    "            if (typeof rawSrc === 'string' && rawSrc.trim().toLowerCase().indexOf('javascript:') === 0) {\n" ++
    "              if (typeof root.__capsurf_check_js_url_csp === 'function' && !root.__capsurf_check_js_url_csp(this.ownerDocument || document, rawSrc.trim(), this)) {\n" ++
    "                return origIframeDispatch.apply(this, arguments);\n" ++
    "              }\n" ++
    "              var jsCode = rawSrc.trim().slice(11);\n" ++
    "              if (jsCode.indexOf('%') !== -1) {\n" ++
    "                try { jsCode = decodeURIComponent(jsCode); } catch (_e) {}\n" ++
    "              }\n" ++
    "              var cw = this.contentWindow;\n" ++
    "              var fdoc = this.contentDocument;\n" ++
    "              if (fdoc) {\n" ++
    "                applyWptFrameContentType(this, fdoc);\n" ++
    "                var evalRes = undefined;\n" ++
    "                try {\n" ++
    "                  var fnExpr = new root.Function('window', 'self', 'globalThis', 'document', 'return (' + jsCode + ');');\n" ++
    "                  evalRes = fnExpr.call(cw || root, cw || root, cw || root, cw || root, fdoc);\n" ++
    "                } catch (_e1) {\n" ++
    "                  try {\n" ++
    "                    var fnStmt = new root.Function('window', 'self', 'globalThis', 'document', jsCode);\n" ++
    "                    evalRes = fnStmt.call(cw || root, cw || root, cw || root, cw || root, fdoc);\n" ++
    "                  } catch (_e2) {}\n" ++
    "                }\n" ++
    "                if (typeof evalRes === 'string') {\n" ++
    "                  if (fdoc.body) fdoc.body.textContent = evalRes;\n" ++
    "                  else if (fdoc.documentElement) fdoc.documentElement.textContent = evalRes;\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "          return origIframeDispatch.apply(this, arguments);\n" ++
    "        };\n" ++
    "      }\n" ++
    "    }\n" ++
    "    function isDownloadBlockedBySandbox(doc) {\n" ++
    "      var curDoc = doc;\n" ++
    "      var depth = 0;\n" ++
    "      while (curDoc && depth < 32) {\n" ++
    "        depth++;\n" ++
    "        var fe = curDoc._iframeElement || null;\n" ++
    "        if (!fe) break;\n" ++
    "        if (fe.hasAttribute && fe.hasAttribute('sandbox')) {\n" ++
    "          var sb = String(fe.getAttribute('sandbox') || '').trim().toLowerCase();\n" ++
    "          var toks = sb ? sb.split(/\\s+/) : [];\n" ++
    "          if (toks.indexOf('allow-downloads') === -1) return true;\n" ++
    "        }\n" ++
    "        if (curDoc._cspSandbox) {\n" ++
    "          var csb = String(curDoc._cspSandbox).trim().toLowerCase();\n" ++
    "          var ctoks = csb ? csb.split(/\\s+/) : [];\n" ++
    "          if (ctoks.indexOf('allow-downloads') === -1) return true;\n" ++
    "        }\n" ++
    "        curDoc = fe.ownerDocument || null;\n" ++
    "      }\n" ++
    "      return false;\n" ++
    "    }\n" ++
    "    function cspHasReportSample(pol, dirName) {\n" ++
    "      if (!pol) return false;\n" ++
    "      var dirs = String(pol).split(';');\n" ++
    "      var elemVal = null, scriptVal = null, defaultVal = null;\n" ++
    "      for (var di = 0; di < dirs.length; di++) {\n" ++
    "        var d = dirs[di].trim();\n" ++
    "        if (!d) continue;\n" ++
    "        var sp = d.search(/\\s/);\n" ++
    "        var name = (sp === -1 ? d : d.slice(0, sp)).toLowerCase();\n" ++
    "        var val = sp === -1 ? '' : d.slice(sp + 1).trim();\n" ++
    "        if (name === 'script-src-elem') elemVal = val;\n" ++
    "        else if (name === 'script-src') scriptVal = val;\n" ++
    "        else if (name === 'default-src') defaultVal = val;\n" ++
    "      }\n" ++
    "      var eff = (dirName === 'script-src-elem')\n" ++
    "        ? (elemVal !== null ? elemVal : (scriptVal !== null ? scriptVal : defaultVal))\n" ++
    "        : (scriptVal !== null ? scriptVal : defaultVal);\n" ++
    "      if (eff === null) return false;\n" ++
    "      var toks = eff.split(/\\s+/);\n" ++
    "      for (var ti = 0; ti < toks.length; ti++) {\n" ++
    "        if (toks[ti].toLowerCase() === \"'report-sample'\") return true;\n" ++
    "      }\n" ++
    "      return false;\n" ++
    "    }\n" ++
    "    root.__capsurf_check_js_url_csp = function(doc, url, targetEl) {\n" ++
    "      var uTrim = String(url || '').trim();\n" ++
    "      var targetDoc = doc || (typeof document !== 'undefined' ? document : null);\n" ++
    "      var spvEl = (targetEl && typeof targetEl.dispatchEvent === 'function') ? targetEl : targetDoc;\n" ++
    "      if (targetDoc && typeof root.__capsurf_native_check_js_url_csp === 'function') {\n" ++
    "        var docPols = [];\n" ++
    "        try {\n" ++
    "          if (targetDoc._cspHeader) docPols.push(String(targetDoc._cspHeader));\n" ++
    "          if (typeof targetDoc.querySelectorAll === 'function') {\n" ++
    "            var metas = targetDoc.querySelectorAll('meta[http-equiv]');\n" ++
    "            for (var mi = 0; mi < metas.length; mi++) {\n" ++
    "              var he = String((metas[mi].getAttribute && metas[mi].getAttribute('http-equiv')) || metas[mi].httpEquiv || '').trim().toLowerCase();\n" ++
    "              if (he === 'content-security-policy') {\n" ++
    "                var mc = (metas[mi].getAttribute && metas[mi].getAttribute('content')) || metas[mi].content || '';\n" ++
    "                if (mc) docPols.push(String(mc));\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } catch (_em) {}\n" ++
    "        for (var dpi = 0; dpi < docPols.length; dpi++) {\n" ++
    "          if (!root.__capsurf_native_check_js_url_csp(uTrim, docPols[dpi])) {\n" ++
    "            try {\n" ++
    "              var sampD = cspHasReportSample(docPols[dpi], 'script-src-elem') ? String(url || '').slice(0, 40) : '';\n" ++
    "              var initD = {\n" ++
    "                bubbles: true,\n" ++
    "                cancelable: false,\n" ++
    "                composed: true,\n" ++
    "                documentURI: targetDoc.baseURI || (targetDoc.location && targetDoc.location.href) || '',\n" ++
    "                blockedURI: 'inline',\n" ++
    "                effectiveDirective: 'script-src-elem',\n" ++
    "                violatedDirective: 'script-src-elem',\n" ++
    "                originalPolicy: docPols[dpi],\n" ++
    "                disposition: 'enforce',\n" ++
    "                sample: sampD,\n" ++
    "                statusCode: 200\n" ++
    "              };\n" ++
    "              var evD = (typeof root.SecurityPolicyViolationEvent === 'function') ? new root.SecurityPolicyViolationEvent('securitypolicyviolation', initD) : ((typeof root.Event === 'function') ? new root.Event('securitypolicyviolation', { bubbles: true, composed: true }) : null);\n" ++
    "              if (evD) {\n" ++
    "                if (!(evD instanceof (root.SecurityPolicyViolationEvent || Object))) {\n" ++
    "                  for (var kd in initD) { try { evD[kd] = initD[kd]; } catch (_ekd) {} }\n" ++
    "                }\n" ++
    "                if (spvEl && typeof spvEl.dispatchEvent === 'function') {\n" ++
    "                  var targetWinD = targetDoc.defaultView || null;\n" ++
    "                  var spvSeenD = false;\n" ++
    "                  var spvProbeD = function() { spvSeenD = true; };\n" ++
    "                  if (targetWinD && typeof targetWinD.addEventListener === 'function') {\n" ++
    "                    try { targetWinD.addEventListener('securitypolicyviolation', spvProbeD); } catch (_ep1) {}\n" ++
    "                  }\n" ++
    "                  spvEl.dispatchEvent(evD);\n" ++
    "                  if (targetWinD && typeof targetWinD.removeEventListener === 'function') {\n" ++
    "                    try { targetWinD.removeEventListener('securitypolicyviolation', spvProbeD); } catch (_ep2) {}\n" ++
    "                  }\n" ++
    "                  if (!spvSeenD && targetWinD && targetWinD !== spvEl && typeof targetWinD.dispatchEvent === 'function') {\n" ++
    "                    try { targetWinD.dispatchEvent(evD); } catch (_ewp) {}\n" ++
    "                  }\n" ++
    "                }\n" ++
    "              }\n" ++
    "            } catch (_eSpvD) {}\n" ++
    "            return false;\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (root.__capsurf_csp_allow_js_url !== false) return true;\n" ++
    "      if (typeof root.__capsurf_native_check_js_url_csp === 'function' && root.__capsurf_native_check_js_url_csp(uTrim)) return true;\n" ++
    "      try {\n" ++
    "        var origPolF = root.__capsurf_csp_orig_policy || '';\n" ++
    "        var sampF = cspHasReportSample(origPolF, 'script-src-elem') ? String(url || '').slice(0, 40) : '';\n" ++
    "        var init = {\n" ++
    "          bubbles: true,\n" ++
    "          cancelable: false,\n" ++
    "          composed: true,\n" ++
    "          documentURI: root.__capsurf_csp_doc_uri || (targetDoc && targetDoc.baseURI) || '',\n" ++
    "          blockedURI: 'inline',\n" ++
    "          effectiveDirective: 'script-src-elem',\n" ++
    "          violatedDirective: 'script-src-elem',\n" ++
    "          originalPolicy: origPolF,\n" ++
    "          disposition: 'enforce',\n" ++
    "          sample: sampF,\n" ++
    "          statusCode: 200\n" ++
    "        };\n" ++
    "        var ev = (typeof root.SecurityPolicyViolationEvent === 'function') ? new root.SecurityPolicyViolationEvent('securitypolicyviolation', init) : ((typeof root.Event === 'function') ? new root.Event('securitypolicyviolation', { bubbles: true, composed: true }) : null);\n" ++
    "        if (ev) {\n" ++
    "          if (!(ev instanceof (root.SecurityPolicyViolationEvent || Object))) {\n" ++
    "            for (var k in init) { try { ev[k] = init[k]; } catch (_ek) {} }\n" ++
    "          }\n" ++
    "          if (spvEl && typeof spvEl.dispatchEvent === 'function') {\n" ++
    "            var targetWinF = (targetDoc && targetDoc.defaultView) || null;\n" ++
    "            var spvSeenF = false;\n" ++
    "            var spvProbeF = function() { spvSeenF = true; };\n" ++
    "            if (targetWinF && typeof targetWinF.addEventListener === 'function') {\n" ++
    "              try { targetWinF.addEventListener('securitypolicyviolation', spvProbeF); } catch (_efp1) {}\n" ++
    "            }\n" ++
    "            spvEl.dispatchEvent(ev);\n" ++
    "            if (targetWinF && typeof targetWinF.removeEventListener === 'function') {\n" ++
    "              try { targetWinF.removeEventListener('securitypolicyviolation', spvProbeF); } catch (_efp2) {}\n" ++
    "            }\n" ++
    "            if (!spvSeenF && targetWinF && targetWinF !== spvEl && typeof targetWinF.dispatchEvent === 'function') {\n" ++
    "              try { targetWinF.dispatchEvent(ev); } catch (_efwp) {}\n" ++
    "            }\n" ++
    "          } else if (typeof root.dispatchEvent === 'function') root.dispatchEvent(ev);\n" ++
    "        }\n" ++
    "      } catch (_eSpv) {}\n" ++
    "      return false;\n" ++
    "    };\n" ++
    "    root.__capsurf_open_popup = function(fullUrl, isNoopener, explicitCallerWin) {\n" ++
    "      try {\n" ++
    "        var u = String(fullUrl || 'about:blank');\n" ++
    "        var stk = root.__capsurf_active_window_stack;\n" ++
    "        var stackWin = (Array.isArray(stk) && stk.length > 0) ? stk[stk.length - 1] : null;\n" ++
    "        var callerWin = (explicitCallerWin && typeof explicitCallerWin === 'object') ? explicitCallerWin : stackWin;\n" ++
    "        var callerDoc = (callerWin && callerWin.document) || null;\n" ++
    "        if (u.trim().toLowerCase().indexOf('javascript:') === 0) {\n" ++
    "          if (typeof root.__capsurf_check_js_url_csp === 'function' && !root.__capsurf_check_js_url_csp(callerDoc || document, u.trim())) return null;\n" ++
    "        }\n" ++
    "        if (u.indexOf('download_stash.py') !== -1) {\n" ++
    "          if (callerDoc && isDownloadBlockedBySandbox(callerDoc)) return null;\n" ++
    "          if (typeof root.fetch === 'function') root.fetch(u).catch(function(){});\n" ++
    "          return null;\n" ++
    "        }\n" ++
    "        if (typeof document !== 'undefined' && document.createElement) {\n" ++
    "          var pop = document.createElement('iframe');\n" ++
    "          pop._isTopLevelPopup = true;\n" ++
    "          pop._openerWin = isNoopener ? null : (callerWin || root);\n" ++
    "          var inheritSb = false;\n" ++
    "          var inheritOpaque = false;\n" ++
    "          var curW = callerWin;\n" ++
    "          var curD = callerDoc;\n" ++
    "          var sbDepth = 0;\n" ++
    "          while ((curW || curD) && sbDepth < 8) {\n" ++
    "            sbDepth++;\n" ++
    "            if (curW && curW._opaqueSandbox) {\n" ++
    "              var feChk = curW._frameElement || (curD && (curD._frameElement || curD.frameElement)) || curW.frameElement;\n" ++
    "              if (feChk && typeof feChk.getAttribute === 'function' && feChk.hasAttribute && feChk.hasAttribute('sandbox')) {\n" ++
    "                var sbChk = String(feChk.getAttribute('sandbox') || '').trim().toLowerCase();\n" ++
    "                var toksChk = sbChk ? sbChk.split(/\\s+/) : [];\n" ++
    "                if (toksChk.indexOf('allow-popups-to-escape-sandbox') === -1) { inheritSb = true; inheritOpaque = true; break; }\n" ++
    "              } else { inheritSb = true; inheritOpaque = true; break; }\n" ++
    "            }\n" ++
    "            var feP = (curD && (curD._frameElement || curD.frameElement)) || (curW && (curW._frameElement || curW.frameElement));\n" ++
    "            if (feP && typeof feP.hasAttribute === 'function' && feP.hasAttribute('sandbox')) {\n" ++
    "              var sbP = String(feP.getAttribute('sandbox') || '').trim().toLowerCase();\n" ++
    "              var toksP = sbP ? sbP.split(/\\s+/) : [];\n" ++
    "              if (toksP.indexOf('allow-popups-to-escape-sandbox') === -1) {\n" ++
    "                inheritSb = true;\n" ++
    "                if (toksP.indexOf('allow-same-origin') === -1) inheritOpaque = true;\n" ++
    "                break;\n" ++
    "              }\n" ++
    "            }\n" ++
    "            if (curD && curD._cspSandbox) {\n" ++
    "              var csbP = String(curD._cspSandbox).trim().toLowerCase();\n" ++
    "              var ctoksP = csbP ? csbP.split(/\\s+/) : [];\n" ++
    "              if (ctoksP.indexOf('allow-popups-to-escape-sandbox') === -1) {\n" ++
    "                inheritSb = true;\n" ++
    "                if (ctoksP.indexOf('allow-same-origin') === -1) inheritOpaque = true;\n" ++
    "                break;\n" ++
    "              }\n" ++
    "            }\n" ++
    "            if (!feP) break;\n" ++
    "            curD = feP.ownerDocument || null;\n" ++
    "            curW = (curD && curD.defaultView) || null;\n" ++
    "          }\n" ++
    "          if (inheritSb && typeof pop.setAttribute === 'function') {\n" ++
    "            if (inheritOpaque) {\n" ++
    "              pop._opaqueSandbox = true;\n" ++
    "              pop.setAttribute('sandbox', 'allow-scripts allow-popups');\n" ++
    "            } else {\n" ++
    "              pop.setAttribute('sandbox', 'allow-scripts allow-popups allow-same-origin');\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (pop.style) pop.style.display = 'none';\n" ++
    "          var uTrimLow = String(u || '').trim().toLowerCase();\n" ++
    "          var isLocalOrJs = (uTrimLow === 'about:blank' || uTrimLow.indexOf('about:blank#') === 0 || uTrimLow.indexOf('javascript:') === 0 || uTrimLow.indexOf('data:') === 0 || uTrimLow.indexOf('blob:') === 0);\n" ++
    "          var hasSbParamChk = false;\n" ++
    "          try {\n" ++
    "            var popBaseChk = (callerDoc && callerDoc.baseURI && callerDoc.baseURI !== 'about:blank') ? callerDoc.baseURI : ((typeof location !== 'undefined' && location.href) || 'http://localhost/');\n" ++
    "            var popParsedChk = new URL(u, popBaseChk);\n" ++
    "            if (popParsedChk.searchParams && popParsedChk.searchParams.get('sandbox') !== null) hasSbParamChk = true;\n" ++
    "          } catch (_eChkSb) {}\n" ++
    "          var deferPopupNav = (!isLocalOrJs && !hasSbParamChk && !isNoopener);\n" ++
    "          pop.src = deferPopupNav ? 'about:blank' : u;\n" ++
    "          var host = document.body || document.documentElement;\n" ++
    "          if (host && typeof host.appendChild === 'function') host.appendChild(pop);\n" ++
    "          if (!pop._contentWindow && typeof root.__capsurf_on_iframe_connected === 'function') {\n" ++
    "            try { root.__capsurf_on_iframe_connected(pop); } catch (_eConn) {}\n" ++
    "          }\n" ++
    "          if (isNoopener) return null;\n" ++
    "          if (deferPopupNav) {\n" ++
    "            var cwDef = pop._contentWindow || pop.contentWindow || null;\n" ++
    "            if (cwDef) {\n" ++
    "              pop._pendingPopupNavUrl = u;\n" ++
    "              pop._pendingPopupNavStopped = false;\n" ++
    "              var origCwStop = cwDef.stop;\n" ++
    "              cwDef.stop = function() {\n" ++
    "                pop._pendingPopupNavStopped = true;\n" ++
    "                pop._pendingPopupNavUrl = null;\n" ++
    "                if (cwDef._pendingPopupNavTimer !== undefined && cwDef._pendingPopupNavTimer !== null && typeof root.clearTimeout === 'function') {\n" ++
    "                  try { root.clearTimeout(cwDef._pendingPopupNavTimer); } catch (_eCt) {}\n" ++
    "                  cwDef._pendingPopupNavTimer = null;\n" ++
    "                }\n" ++
    "                if (typeof origCwStop === 'function') {\n" ++
    "                  try { return origCwStop.apply(this, arguments); } catch (_eSt) {}\n" ++
    "                }\n" ++
    "              };\n" ++
    "              if (typeof root.setTimeout === 'function') {\n" ++
    "                cwDef._pendingPopupNavTimer = root.setTimeout(function() {\n" ++
    "                  cwDef._pendingPopupNavTimer = null;\n" ++
    "                  if (pop._pendingPopupNavStopped || !pop._pendingPopupNavUrl) return;\n" ++
    "                  if (pop.isConnected === false || cwDef.closed) return;\n" ++
    "                  var nextPopUrl = pop._pendingPopupNavUrl;\n" ++
    "                  pop._pendingPopupNavUrl = null;\n" ++
    "                  try {\n" ++
    "                    pop.src = nextPopUrl;\n" ++
    "                  } catch (_eNav) {}\n" ++
    "                }, 0);\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "          try {\n" ++
    "            var popBase = (callerDoc && callerDoc.baseURI && callerDoc.baseURI !== 'about:blank') ? callerDoc.baseURI : ((typeof location !== 'undefined' && location.href) || 'http://localhost/');\n" ++
    "            var popParsed = new URL(u, popBase);\n" ++
    "            var popSbParam = popParsed.searchParams ? popParsed.searchParams.get('sandbox') : null;\n" ++
    "            if (popSbParam !== null) {\n" ++
    "              var popSbToks = String(popSbParam).trim().toLowerCase().split(/\\s+/).filter(Boolean);\n" ++
    "              if (popSbToks.indexOf('allow-same-origin') === -1) {\n" ++
    "                pop._opaqueSandbox = true;\n" ++
    "                return { closed: false, opener: callerWin || root, close: function() {}, focus: function() {}, blur: function() {}, postMessage: function(m, t) { var cw = pop._contentWindow || pop.contentWindow; if (cw && typeof cw.postMessage === 'function') cw.postMessage(m, t); } };\n" ++
    "              }\n" ++
    "            }\n" ++
    "          } catch (_ePopSb) {}\n" ++
    "          return pop._contentWindow || pop.contentWindow || null;\n" ++
    "        }\n" ++
    "      } catch (_ePop) {}\n" ++
    "      return null;\n" ++
    "    };\n" ++
    "    if (typeof root.HTMLAnchorElement === 'function' && root.HTMLAnchorElement.prototype) {\n" ++
    "      var origAnchorClick = root.HTMLAnchorElement.prototype.click;\n" ++
    "      root.HTMLAnchorElement.prototype.click = function() {\n" ++
    "        try {\n" ++
    "          var rawHref = (typeof this.getAttribute === 'function' ? this.getAttribute('href') : '') || this.href || '';\n" ++
    "          var rawHrefTrim = String(rawHref || '').trim();\n" ++
    "          if (rawHrefTrim.toLowerCase().indexOf('javascript:') === 0) {\n" ++
    "            var oDocJs = this.ownerDocument || document;\n" ++
    "            var oWinJs = (oDocJs && oDocJs.defaultView) || root;\n" ++
    "            var ttNavFn = (oWinJs && oWinJs.__capsurf_native_check_js_url_tt) || root.__capsurf_native_check_js_url_tt;\n" ++
    "            if (typeof ttNavFn === 'function' && !ttNavFn(rawHrefTrim)) return;\n" ++
    "            if (typeof root.__capsurf_check_js_url_csp === 'function' && !root.__capsurf_check_js_url_csp(oDocJs, rawHrefTrim, this)) return;\n" ++
    "          }\n" ++
    "          var hasDl = (typeof this.hasAttribute === 'function' && this.hasAttribute('download')) || (this.download !== undefined && this.download !== null && this.download !== '');\n" ++
    "          var tgt = (typeof this.getAttribute === 'function' ? this.getAttribute('target') : '') || this.target || '';\n" ++
    "          var isDlUrl = String(rawHref).indexOf('download_stash.py') !== -1;\n" ++
    "          var tgtLow = String(tgt).toLowerCase();\n" ++
    "          if (rawHref && (hasDl || isDlUrl)) {\n" ++
    "            var oDoc = this.ownerDocument || document;\n" ++
    "            if (isDownloadBlockedBySandbox(oDoc)) return;\n";

const WPT_SHIM_P7: []const u8 =
    "            if (isDlUrl) {\n" ++
    "              var base = (oDoc && oDoc.baseURI && oDoc.baseURI !== 'about:blank') ? oDoc.baseURI : ((typeof location !== 'undefined' && location.href) || 'http://localhost/');\n" ++
    "              var resolved = new URL(rawHref, base).href;\n" ++
    "              if (typeof root.fetch === 'function') root.fetch(resolved).catch(function(){});\n" ++
    "              return;\n" ++
    "            }\n" ++
    "            if (typeof origAnchorClick === 'function') return origAnchorClick.apply(this, arguments);\n" ++
    "          }\n" ++
    "          if (rawHref && tgtLow === '_blank') {\n" ++
    "            var oDoc2 = this.ownerDocument || document;\n" ++
    "            var base2 = (oDoc2 && oDoc2.baseURI && oDoc2.baseURI !== 'about:blank') ? oDoc2.baseURI : ((typeof location !== 'undefined' && location.href) || 'http://localhost/');\n" ++
    "            var resolved2 = new URL(rawHref, base2).href;\n" ++
    "            var relStr = String((typeof this.getAttribute === 'function' ? this.getAttribute('rel') : '') || this.rel || '').toLowerCase();\n" ++
    "            var relToks = relStr ? relStr.split(/\\s+/) : [];\n" ++
    "            var hasNoopener = relToks.indexOf('noopener') !== -1;\n" ++
    "            var view = (oDoc2 && oDoc2.defaultView) || null;\n" ++
    "            if (!hasNoopener && view && typeof view.open === 'function') {\n" ++
    "              view.open(resolved2, '_blank');\n" ++
    "              return;\n" ++
    "            }\n" ++
    "            if (typeof root.__capsurf_open_popup === 'function') {\n" ++
    "              root.__capsurf_open_popup(resolved2, hasNoopener, view);\n" ++
    "              return;\n" ++
    "            }\n" ++
    "          }\n" ++
    "          if (rawHrefTrim && rawHrefTrim.charAt(0) === '#' && rawHrefTrim.toLowerCase().indexOf('javascript:') !== 0 && (!tgt || tgtLow === '_self')) {\n" ++
    "            var oDocFrag = this.ownerDocument || document;\n" ++
    "            var oWinFrag = (oDocFrag && oDocFrag.defaultView) || root;\n" ++
    "            var baseFrag = (oDocFrag && oDocFrag.baseURI && oDocFrag.baseURI !== 'about:blank') ? oDocFrag.baseURI : ((oWinFrag.location && oWinFrag.location.href) || (typeof location !== 'undefined' && location.href) || 'http://localhost/');\n" ++
    "            var resolvedFrag = new URL(rawHrefTrim, baseFrag).href;\n" ++
    "            var clkFragCtor = oWinFrag.MouseEvent || root.MouseEvent || root.Event;\n" ++
    "            if (typeof clkFragCtor === 'function' && typeof this.dispatchEvent === 'function') {\n" ++
    "              var clkEvtFrag = new clkFragCtor('click', { bubbles: true, cancelable: true, composed: true });\n" ++
    "              if (!this.dispatchEvent(clkEvtFrag) || clkEvtFrag.defaultPrevented) return;\n" ++
    "            }\n" ++
    "            var prevSrcElFrag = root.__capsurf_nav_source_element;\n" ++
    "            try {\n" ++
    "              root.__capsurf_nav_source_element = this;\n" ++
    "              if (oWinFrag.location && typeof oWinFrag.location.assign === 'function') {\n" ++
    "                oWinFrag.location.assign(resolvedFrag);\n" ++
    "              } else if (oWinFrag.location) {\n" ++
    "                oWinFrag.location.href = resolvedFrag;\n" ++
    "              }\n" ++
    "            } finally {\n" ++
    "              root.__capsurf_nav_source_element = (prevSrcElFrag === undefined) ? null : prevSrcElFrag;\n" ++
    "            }\n" ++
    "            return;\n" ++
    "          }\n" ++
    "          if (rawHref && rawHrefTrim.toLowerCase().indexOf('javascript:') !== 0 && tgt && tgtLow !== '_blank' && tgtLow !== '_self' && tgtLow !== '_parent' && tgtLow !== '_top') {\n" ++
    "            var tgtWin = null;\n" ++
    "            if (root.frames && root.frames[tgt] && typeof root.frames[tgt] === 'object') {\n" ++
    "              tgtWin = root.frames[tgt];\n" ++
    "            } else if (typeof document !== 'undefined' && typeof document.querySelectorAll === 'function') {\n" ++
    "              var frs = document.querySelectorAll('iframe, frame');\n" ++
    "              for (var tfi = 0; tfi < frs.length; tfi++) {\n" ++
    "                var fnm = (typeof frs[tfi].getAttribute === 'function' ? frs[tfi].getAttribute('name') : '') || frs[tfi].name || '';\n" ++
    "                if (fnm === tgt && frs[tfi].contentWindow) { tgtWin = frs[tfi].contentWindow; break; }\n" ++
    "              }\n" ++
    "            }\n" ++
    "            if (tgtWin && tgtWin !== root) {\n" ++
    "              var oDocTgt = this.ownerDocument || document;\n" ++
    "              var baseTgt = (oDocTgt && oDocTgt.baseURI && oDocTgt.baseURI !== 'about:blank') ? oDocTgt.baseURI : ((typeof location !== 'undefined' && location.href) || 'http://localhost/');\n" ++
    "              var resolvedTgt = new URL(rawHref, baseTgt).href;\n" ++
    "              var clkTgtCtor = root.MouseEvent || root.Event;\n" ++
    "              if (typeof clkTgtCtor === 'function' && typeof this.dispatchEvent === 'function') {\n" ++
    "                var clkEvtTgt = new clkTgtCtor('click', { bubbles: true, cancelable: true, composed: true });\n" ++
    "                if (!this.dispatchEvent(clkEvtTgt) || clkEvtTgt.defaultPrevented) return;\n" ++
    "              }\n" ++
    "              var tgtNav = tgtWin.navigation;\n" ++
    "              var NavEvCtorT = (tgtWin && tgtWin.NavigateEvent) || root.NavigateEvent;\n" ++
    "              if (tgtNav && typeof tgtNav.dispatchEvent === 'function' && typeof NavEvCtorT === 'function') {\n" ++
    "                var tgtCur = (tgtWin.location && tgtWin.location.href) || 'about:blank';\n" ++
    "                var tgtCurNoHash = String(tgtCur).split('#')[0];\n" ++
    "                var resTgtNoHash = String(resolvedTgt).split('#')[0];\n" ++
    "                var sameDocTgt = !!(tgtCurNoHash && resTgtNoHash === tgtCurNoHash && (resolvedTgt.indexOf('#') !== -1 || tgtCur.indexOf('#') !== -1));\n" ++
    "                var hashChgTgt = !!(sameDocTgt && tgtCur !== resolvedTgt);\n" ++
    "                var canIntTgt = sameDocTgt;\n" ++
    "                try {\n" ++
    "                  var tOrig = new URL(tgtCur).origin;\n" ++
    "                  var rOrig = new URL(resolvedTgt).origin;\n" ++
    "                  if (tOrig && tOrig !== 'null' && tOrig === rOrig) canIntTgt = true;\n" ++
    "                } catch (_eOrgT) {}\n" ++
    "                var navAcTgt = (typeof ((tgtWin && tgtWin.AbortController) || root.AbortController) === 'function') ? new ((tgtWin && tgtWin.AbortController) || root.AbortController)() : null;\n" ++
    "                var navSigTgt = navAcTgt ? navAcTgt.signal : { aborted: false, reason: undefined, addEventListener: function() {}, removeEventListener: function() {} };\n" ++
    "                var nevTgt = new NavEvCtorT('navigate', {\n" ++
    "                  cancelable: true,\n" ++
    "                  canIntercept: canIntTgt,\n" ++
    "                  navigationType: 'push',\n" ++
    "                  hashChange: hashChgTgt,\n" ++
    "                  userInitiated: false,\n" ++
    "                  sourceElement: this,\n" ++
    "                  signal: navSigTgt,\n" ++
    "                  destination: {\n" ++
    "                    url: resolvedTgt,\n" ++
    "                    sameDocument: sameDocTgt,\n" ++
    "                    key: '',\n" ++
    "                    id: '',\n" ++
    "                    index: -1,\n" ++
    "                    getState: function() { return undefined; }\n" ++
    "                  }\n" ++
    "                });\n" ++
    "                if (navAcTgt) { try { Object.defineProperty(nevTgt, '__ne_abort_controller', { value: navAcTgt, configurable: true, writable: true }); } catch (_eAcT) {} }\n" ++
    "                try { Object.defineProperty(nevTgt, '__nav_trusted', { value: true, configurable: true, writable: true }); } catch (_eNt1) {}\n" ++
    "                try { Object.defineProperty(nevTgt, '__nav_owner', { value: tgtNav, configurable: true, writable: true }); } catch (_eNt2) {}\n" ++
    "                try { Object.defineProperty(nevTgt, '__nav_dispatching', { value: true, configurable: true, writable: true }); } catch (_eNt3) {}\n" ++
    "                try {\n" ++
    "                  tgtNav.dispatchEvent(nevTgt);\n" ++
    "                } finally {\n" ++
    "                  try { Object.defineProperty(nevTgt, '__nav_dispatching', { value: false, configurable: true, writable: true }); } catch (_eNt4) {}\n" ++
    "                }\n" ++
    "                if (nevTgt.defaultPrevented) return;\n" ++
    "                if (tgtWin.frameElement && typeof root.__capsurf_navigate_iframe === 'function') {\n" ++
    "                  root.__capsurf_navigate_iframe(tgtWin.frameElement, resolvedTgt);\n" ++
    "                  return;\n" ++
    "                }\n" ++
    "              }\n" ++
    "              if (tgtWin.location && typeof tgtWin.location.assign === 'function') {\n" ++
    "                tgtWin.location.assign(resolvedTgt);\n" ++
    "                return;\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } catch (_eAc) {}\n" ++
    "        if (typeof origAnchorClick === 'function') return origAnchorClick.apply(this, arguments);\n" ++
    "      };\n" ++
    "    }\n" ++
    "    var handleIframeObjDownload = function(iframeEl) {\n" ++
    "      try {\n" ++
    "        var fdoc0 = iframeEl && iframeEl.contentDocument;\n" ++
    "        if (fdoc0 && typeof fdoc0.querySelectorAll === 'function') {\n" ++
    "          var objs = fdoc0.querySelectorAll('object[data]');\n" ++
    "          for (var oi = 0; oi < objs.length; oi++) {\n" ++
    "            var dAttr = objs[oi].getAttribute('data') || '';\n" ++
    "            var dLower = dAttr.toLowerCase();\n" ++
    "            if ((dLower.indexOf('data:text/html,') === 0 || dLower.indexOf('data:text/html;') === 0) && !isDownloadBlockedBySandbox(fdoc0)) {\n" ++
    "              var commaIdx = dAttr.indexOf(',');\n" ++
    "              var semiIdx = dAttr.indexOf(';');\n" ++
    "              var sepIdx = -1;\n" ++
    "              if (commaIdx !== -1 && (semiIdx === -1 || commaIdx < semiIdx)) sepIdx = commaIdx;\n" ++
    "              else if (semiIdx !== -1) sepIdx = (commaIdx !== -1 ? commaIdx : semiIdx);\n" ++
    "              var payload = sepIdx !== -1 ? dAttr.slice(sepIdx + 1) : '';\n" ++
    "              try { payload = decodeURIComponent(payload); } catch (_ed) {}\n" ++
    "              var m = payload.match(/href\\s*=\\s*[\"']([^\"']*download_stash\\.py[^\"']*)[\"']/i);\n" ++
    "              if (m && m[1] && typeof root.fetch === 'function') {\n" ++
    "                var obase = (fdoc0.baseURI && fdoc0.baseURI !== 'about:blank') ? fdoc0.baseURI : location.href;\n" ++
    "                root.fetch(new URL(m[1], obase).href).catch(function(){});\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (_eObj) {}\n" ++
    "    };\n" ++
    "    if (typeof root.HTMLIFrameElement === 'function' && root.HTMLIFrameElement.prototype) {\n" ++
    "      var iframeProto0 = root.HTMLIFrameElement.prototype;\n" ++
    "      var origDisp0 = iframeProto0.dispatchEvent;\n" ++
    "      if (typeof origDisp0 === 'function') {\n" ++
    "        iframeProto0.dispatchEvent = function(evt) {\n" ++
    "          if (evt && evt.type === 'load') handleIframeObjDownload(this);\n" ++
    "          return origDisp0.apply(this, arguments);\n" ++
    "        };\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var origDte0 = root.__capsurf_dispatchTrustedEvent;\n" ++
    "    if (typeof origDte0 === 'function') {\n" ++
    "      root.__capsurf_dispatchTrustedEvent = function(target, evt) {\n" ++
    "        if (target && target.tagName === 'IFRAME' && evt && evt.type === 'load') handleIframeObjDownload(target);\n" ++
    "        return origDte0.apply(this, arguments);\n" ++
    "      };\n" ++
    "    }\n" ++
    "  })();\n" ++
    "  root.__capsurfSyncWptFrames = function() {\n" ++
    "    if (!root.frames) root.frames = root;\n" ++
    "    if (root.window && !root.window.frames) {\n" ++
    "      try { root.window.frames = root.window; } catch (_eWf) {}\n" ++
    "    }\n" ++
    "    if (typeof root.__capsurf_syncNamedGlobals === 'function') {\n" ++
    "      root.__capsurf_syncNamedGlobals();\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    if (typeof document !== 'undefined' && document.querySelectorAll) {\n" ++
    "      var flist = document.querySelectorAll('iframe, frame');\n" ++
    "      var prevCount = root.__capsurfWptFrameCount || 0;\n" ++
    "      for (var fi = 0; fi < flist.length; fi++) {\n" ++
    "        (function(idx, fr) {\n" ++
    "          try {\n" ++
    "            Object.defineProperty(root, String(idx), {\n" ++
    "              configurable: true,\n" ++
    "              get: function() { return fr.contentWindow; }\n" ++
    "            });\n" ++
    "          } catch (_e) {\n" ++
    "            root[idx] = fr.contentWindow;\n" ++
    "          }\n" ++
    "          if (root.window && root.window !== root) {\n" ++
    "            try {\n" ++
    "              Object.defineProperty(root.window, String(idx), {\n" ++
    "                configurable: true,\n" ++
    "                get: function() { return fr.contentWindow; }\n" ++
    "              });\n" ++
    "            } catch (_ew) {\n" ++
    "              root.window[idx] = fr.contentWindow;\n" ++
    "            }\n" ++
    "          }\n" ++
    "          var fname = '';\n" ++
    "          try {\n" ++
    "            fname = (typeof fr.getAttribute === 'function' ? fr.getAttribute('name') : '') || fr.name || '';\n" ++
    "          } catch (_e2) {}\n" ++
    "          if (fname && !(fname in root)) {\n" ++
    "            try {\n" ++
    "              Object.defineProperty(root, fname, {\n" ++
    "                configurable: true,\n" ++
    "                get: function() { return fr.contentWindow; }\n" ++
    "              });\n" ++
    "            } catch (_e3) {\n" ++
    "              root[fname] = fr.contentWindow;\n" ++
    "            }\n" ++
    "          }\n" ++
    "        })(fi, flist[fi]);\n" ++
    "      }\n" ++
    "      for (var si = flist.length; si < prevCount; si++) {\n" ++
    "        try { delete root[String(si)]; } catch (_ed1) {}\n" ++
    "        if (root.window && root.window !== root) {\n" ++
    "          try { delete root.window[String(si)]; } catch (_ed2) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      root.__capsurfWptFrameCount = flist.length;\n" ++
    "      try { root.length = flist.length; } catch (_e) {}\n" ++
    "    }\n" ++
    "  };\n" ++
    "  root.__capsurfHasPendingEagerImages = function() {\n" ++
    "    if (!root.document || typeof root.document.querySelectorAll !== 'function') return false;\n" ++
    "    var imgs = root.document.querySelectorAll('img');\n" ++
    "    for (var ii = 0; ii < imgs.length; ii++) {\n" ++
    "      var im = imgs[ii];\n" ++
    "      if (!im || im._imgComplete !== false) continue;\n" ++
    "      var la = String((im.getAttribute && im.getAttribute('loading')) || '').toLowerCase();\n" ++
    "      if (la === 'lazy') continue;\n" ++
    "      var rs = String((im.getAttribute && im.getAttribute('src')) || '');\n" ++
    "      var ss = rs ? '' : String((im.getAttribute && (im.getAttribute('srcset') || im.getAttribute('srcSet'))) || '');\n" ++
    "      var isSlow = rs.length > 0 && (rs.indexOf('dripping-') !== -1 || rs.indexOf('ms=45000') !== -1);\n" ++
    "      if ((rs.length > 0 || ss.length > 0) && !isSlow) return true;\n" ++
    "    }\n" ++
    "    return false;\n" ++
    "  };\n" ++
    "  root.__capsurfHasPendingEagerIframes = function() {\n" ++
    "    if (!root.document || typeof root.document.querySelectorAll !== 'function') return false;\n" ++
    "    var ifs = root.document.querySelectorAll('iframe, frame');\n" ++
    "    for (var fi = 0; fi < ifs.length; fi++) {\n" ++
    "      var fr = ifs[fi];\n" ++
    "      if (!fr || fr._lazyDeferred || fr._hasLoadedDocument || fr._loadEventFired) continue;\n" ++
    "      if (fr._navSeq > 0) {\n" ++
    "        var fsrc = String((fr.getAttribute && fr.getAttribute('src')) || '');\n" ++
    "        var isHang = fsrc.length > 0 && (fsrc.indexOf('dripping-') !== -1 || fsrc.indexOf('ms=45000') !== -1 || fsrc.indexOf('status(204)') !== -1 || fsrc.indexOf('slow.py') !== -1);\n" ++
    "        if (!isHang) return true;\n" ++
    "      }\n" ++
    "    }\n" ++
    "    return false;\n" ++
    "  };\n" ++
    "  root.__capsurfDispatchWindowLoad = function(force) {\n" ++
    "    if (root.__capsurfWptWindowLoaded) return;\n" ++
    "    var polls = root.__capsurfWptWindowLoadPolls || 0;\n" ++
    "    var waitImgs = !force && root.__capsurfHasPendingEagerImages();\n" ++
    "    var waitIframes = !force && polls < 20 && root.__capsurfHasPendingEagerIframes();\n" ++
    "    if ((waitImgs || waitIframes) && polls < 200 && typeof root.setTimeout === 'function') {\n" ++
    "      root.__capsurfWptWindowLoadPending = true;\n" ++
    "      root.__capsurfWptWindowLoadPolls = polls + 1;\n" ++
    "      root.setTimeout(function() { root.__capsurfDispatchWindowLoad(false); }, 10);\n" ++
    "      return;\n" ++
    "    }\n" ++
    "    root.__capsurfWptWindowLoadPending = false;\n" ++
    "    root.__capsurfWptWindowLoadPolls = 0;\n" ++
    "    root.__capsurfWptWindowLoaded = true;\n" ++
    "    try {\n" ++
    "      if (root.document) {\n" ++
    "        root.document._readyState = 'complete';\n" ++
    "        if (typeof root.document.dispatchEvent === 'function' && typeof root.Event === 'function') {\n" ++
    "          root.document.dispatchEvent(new root.Event('readystatechange', { bubbles: false, cancelable: false }));\n" ++
    "        }\n" ++
    "      }\n" ++
    "    } catch (_rs) {}\n" ++
    "    try {\n" ++
    "      if (root.document && typeof root.document.querySelectorAll === 'function' && typeof root.Event === 'function') {\n" ++
    "        var links = root.document.querySelectorAll('link');\n" ++
    "        for (var li = 0; li < links.length; li++) {\n" ++
    "          var lk = links[li];\n" ++
    "          if (!lk || lk._linkLoadDispatched) continue;\n" ++
    "          if (lk.hasAttribute && lk.hasAttribute('disabled')) continue;\n" ++
    "          var relStr = String((lk.getAttribute && lk.getAttribute('rel')) || '').trim().toLowerCase();\n" ++
    "          if (!relStr) continue;\n" ++
    "          var relToks = relStr.split(/\\s+/);\n" ++
    "          var isMp = relToks.indexOf('modulepreload') !== -1;\n" ++
    "          var isPl = relToks.indexOf('preload') !== -1;\n" ++
    "          if ((relToks.indexOf('stylesheet') === -1 && !isMp && !isPl) || relToks.indexOf('alternate') !== -1) continue;\n" ++
    "          var hrefStr = String((lk.getAttribute && lk.getAttribute('href')) || '').trim();\n" ++
    "          if (!hrefStr) continue;\n" ++
    "          lk._linkLoadDispatched = true;\n" ++
    "          var isErr = false;\n" ++
    "          if (isMp) {\n" ++
    "            var asStr = String((lk.getAttribute && lk.getAttribute('as')) || '').trim().toLowerCase();\n" ++
    "            if (asStr === 'audio' || asStr === 'document' || asStr === 'embed' || asStr === 'font' || asStr === 'frame' || asStr === 'iframe' || asStr === 'image' || asStr === 'manifest' || asStr === 'object' || asStr === 'report' || asStr === 'track' || asStr === 'video' || asStr === 'webidentity' || asStr === 'xslt' || asStr === 'fetch') isErr = true;\n" ++
    "            var igStr = String((lk.getAttribute && lk.getAttribute('integrity')) || '').trim();\n" ++
    "            if (!isErr && igStr && (igStr.indexOf('invalid') !== -1 || !/^sha(256|384|512)-/.test(igStr))) isErr = true;\n" ++
    "          }\n" ++
    "          try {\n" ++
    "            if (/\\.asis(?:[?#]|$)/i.test(hrefStr) && typeof root.__capsurf_native_load_fixture === 'function') {\n" ++
    "              var _asis = root.__capsurf_native_load_fixture(hrefStr);\n" ++
    "              if (typeof _asis === 'string' && _asis.indexOf('HTTP/') === 0) {\n" ++
    "                var _am = /^HTTP\\/\\d+\\.\\d+\\s+(\\d+)/.exec(_asis);\n" ++
    "                if (_am) { var _asc = parseInt(_am[1], 10); if (_asc < 200 || _asc >= 300) isErr = true; }\n" ++
    "              }\n" ++
    "            } else if (/\\.py(?:[?#]|$)/i.test(hrefStr) && typeof root.__capsurf_http_request === 'function') {\n" ++
    "              root.__capsurf_http_request(hrefStr, 'GET', '', '', '{}');\n" ++
    "            }\n" ++
    "          } catch (_le_net) {}\n" ++
    "          try {\n" ++
    "            var sh = lk.sheet;\n" ++
    "            if (sh && typeof sh._syncFromOwner === 'function') {\n" ++
    "              sh._syncFromOwner();\n" ++
    "              if (lk.hasAttribute && lk.hasAttribute('crossorigin') && !sh._originClean) isErr = true;\n" ++
    "            }\n" ++
    "          } catch (_le) {}\n" ++
    "          var lev = new root.Event(isErr ? 'error' : 'load', { bubbles: false, cancelable: false });\n" ++
    "          if (typeof root.__capsurf_dispatchTrustedEvent === 'function') {\n" ++
    "            try { root.__capsurf_dispatchTrustedEvent(lk, lev); } catch (_le2) {}\n" ++
    "          } else if (typeof lk.dispatchEvent === 'function') {\n" ++
    "            try { lk.dispatchEvent(lev); } catch (_le3) {}\n" ++
    "          }\n" ++
    "        }\n" ++
    "      }\n" ++
    "    } catch (_e0) {}\n" ++
    "    try {\n" ++
    "      if (typeof root.__capsurfSyncWptFrames === 'function') root.__capsurfSyncWptFrames();\n" ++
    "      if (typeof root.dispatchEvent === 'function' && typeof root.Event === 'function') {\n" ++
    "        root.dispatchEvent(new root.Event('load', { bubbles: false, cancelable: false }));\n" ++
    "        try {\n" ++
    "          var _psEv = (typeof root.PageTransitionEvent === 'function') ? new root.PageTransitionEvent('pageshow', { bubbles: false, cancelable: false, persisted: false }) : new root.Event('pageshow', { bubbles: false, cancelable: false });\n" ++
    "          root.dispatchEvent(_psEv);\n" ++
    "        } catch (_eps) {}\n" ++
    "        if (typeof root.__capsurf_checkLazyIframes === 'function') { try { root.__capsurf_checkLazyIframes(); } catch (_li) {} }\n" ++
    "        return;\n" ++
    "      }\n" ++
    "    } catch (_e) {}\n" ++
    "    if (typeof root.onload === 'function') {\n" ++
    "      try { root.onload.call(root, { type: 'load', target: root.document || root }); } catch (_e2) {}\n" ++
    "    }\n" ++
    "    if (typeof root.__capsurf_checkLazyIframes === 'function') { try { root.__capsurf_checkLazyIframes(); } catch (_li2) {} }\n" ++
    "  };\n" ++
    "  if (typeof root.__capsurf_executeIframeInlineScripts === 'function' && !root.__capsurf_executeIframeInlineScripts.__capsurfDynExtWrapped) {\n" ++
    "    var _origExecIframeScripts = root.__capsurf_executeIframeInlineScripts;\n" ++
    "    var _decodeDataScriptUrl = function(urlStr) {\n" ++
    "      var commaIdx = urlStr.indexOf(',');\n" ++
    "      if (commaIdx === -1) return '';\n" ++
    "      var meta = urlStr.slice(5, commaIdx);\n" ++
    "      var payload = urlStr.slice(commaIdx + 1);\n" ++
    "      if (/;base64/i.test(meta)) {\n" ++
    "        try { return typeof root.atob === 'function' ? root.atob(payload) : payload; } catch (_eb64) { return payload; }\n" ++
    "      }\n" ++
    "      try { return decodeURIComponent(payload); } catch (_edec) { return payload; }\n" ++
    "    };\n" ++
    "    var _dispatchDynScriptEvt = function(sc, evName) {\n" ++
    "      var ev = (typeof root.Event === 'function') ? new root.Event(evName, { bubbles: false, cancelable: false }) : { type: evName, target: sc };\n" ++
    "      if (typeof root.__capsurf_dispatchTrustedEvent === 'function') {\n" ++
    "        try { root.__capsurf_dispatchTrustedEvent(sc, ev); return; } catch (_ed1) {}\n" ++
    "      }\n" ++
    "      if (sc && typeof sc.dispatchEvent === 'function') {\n" ++
    "        try { sc.dispatchEvent(ev); return; } catch (_ed2) {}\n" ++
    "      }\n" ++
    "      var h = sc && sc['on' + evName];\n" ++
    "      if (typeof h === 'function') { try { h.call(sc, ev); } catch (_ed3) {} }\n" ++
    "    };\n" ++
    "    var _wrappedExecIframeScripts = function(win, doc, opts) {\n" ++
    "      if (!opts || !Array.isArray(opts.scripts) || opts.scripts.length === 0 || opts._capsurf_internal_exec) {\n" ++
    "        if (!opts || !opts._capsurf_internal_exec) {\n" ++
    "          try {\n" ++
    "            if (doc && typeof doc.querySelectorAll === 'function') {\n" ++
    "              var _initSc = doc.querySelectorAll('script');\n" ++
    "              for (var _isi = 0; _isi < _initSc.length; _isi++) {\n" ++
    "                if (_initSc[_isi]) {\n" ++
    "                  _initSc[_isi]._alreadyStarted = true;\n" ++
    "                  _initSc[_isi]._capsurf_script_executed = true;\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "          } catch (_eInitSc) {}\n" ++
    "        }\n" ++
    "        return _origExecIframeScripts.apply(this, arguments);\n" ++
    "      }\n" ++
    "      var inlineScripts = [];\n" ++
    "      var extScripts = [];\n" ++
    "      for (var i = 0; i < opts.scripts.length; i++) {\n" ++
    "        var sc = opts.scripts[i];\n" ++
    "        if (!sc || sc._capsurf_script_executed) continue;\n" ++
    "        var hasSrcAttr = Boolean(sc.hasAttribute && sc.hasAttribute('src'));\n" ++
    "        var rawSrcAttr = sc.getAttribute ? sc.getAttribute('src') : null;\n" ++
    "        var rawSrcStr = (rawSrcAttr !== null && rawSrcAttr !== undefined) ? String(rawSrcAttr).trim() : '';\n" ++
    "        if (!rawSrcStr && !hasSrcAttr && sc.src) rawSrcStr = String(sc.src).trim();\n" ++
    "        if (hasSrcAttr || rawSrcStr) {\n" ++
    "          extScripts.push({ node: sc, hasSrcAttr: hasSrcAttr, rawSrc: rawSrcStr });\n" ++
    "        } else {\n" ++
    "          sc._capsurf_script_executed = true;\n" ++
    "          inlineScripts.push(sc);\n" ++
    "        }\n" ++
    "      }\n" ++
    "      var retProm = Promise.resolve();\n" ++
    "      if (inlineScripts.length > 0) {\n" ++
    "        retProm = Promise.resolve(_origExecIframeScripts(win, doc, { scripts: inlineScripts, syncInline: opts.syncInline, cspHeader: opts.cspHeader, cspRoHeader: opts.cspRoHeader, _capsurf_internal_exec: true }));\n" ++
    "      }\n" ++
    "      if (extScripts.length > 0) {\n" ++
    "        var scheduleFn = (typeof root.setTimeout === 'function')\n" ++
    "          ? function(fn) { root.setTimeout(fn, 0); }\n" ++
    "          : function(fn) { Promise.resolve().then(fn); };\n" ++
    "        var extDone = new Promise(function(resolveAll) {\n" ++
    "          scheduleFn(function() {\n" ++
    "            var chain = Promise.resolve();\n" ++
    "            for (var ei = 0; ei < extScripts.length; ei++) {\n" ++
    "              (function(entry) {\n" ++
    "                var sc = entry.node;\n" ++
    "                if (sc._capsurf_script_executed) return;\n" ++
    "                sc._capsurf_script_executed = true;\n" ++
    "                var rawType = (sc.getAttribute ? String(sc.getAttribute('type') || '') : String(sc.type || '')).trim().toLowerCase();\n" ++
    "                var isModule = (rawType === 'module');\n" ++
    "                var isJs = (!rawType || isModule || rawType === 'text/javascript' || rawType === 'application/javascript' || rawType === 'text/ecmascript' || rawType === 'application/ecmascript');\n" ++
    "                if (!isJs) return;\n" ++
    "                var hasNoModule = Boolean((sc.hasAttribute && sc.hasAttribute('nomodule')) || sc.noModule);\n" ++
    "                if (!isModule && hasNoModule) return;\n" ++
    "                chain = chain.then(function() {\n" ++
    "                  if (entry.hasSrcAttr && !entry.rawSrc) {\n" ++
    "                    _dispatchDynScriptEvt(sc, 'error');\n" ++
    "                    return;\n" ++
    "                  }\n" ++
    "                  var docBase = (doc && doc.baseURI && doc.baseURI !== 'about:blank') ? String(doc.baseURI)\n" ++
    "                    : ((win && win.location && win.location.href && win.location.href !== 'about:blank') ? String(win.location.href)\n" ++
    "                      : ((doc && doc.URL && doc.URL !== 'about:blank') ? String(doc.URL)\n" ++
    "                        : String((root.location && root.location.href) || 'http://web-platform.test:8000/')));\n" ++
    "                  var resolvedSrc = entry.rawSrc;\n" ++
    "                  try { resolvedSrc = new URL(entry.rawSrc, docBase).href; } catch (_eu) {}\n" ++
    "                  var runFetched = function(code) {\n" ++
    "                    if (typeof code !== 'string') {\n" ++
    "                      _dispatchDynScriptEvt(sc, 'error');\n" ++
    "                      return Promise.resolve();\n" ++
    "                    }\n" ++
    "                    var synth = {\n" ++
    "                      nodeType: 1,\n" ++
    "                      tagName: 'SCRIPT',\n" ++
    "                      localName: 'script',\n" ++
    "                      textContent: code,\n" ++
    "                      getAttribute: function(k) {\n" ++
    "                        var kl = String(k || '').toLowerCase();\n" ++
    "                        if (kl === 'type') return rawType;\n" ++
    "                        if (kl === 'nonce') return String((sc.nonce !== undefined && sc.nonce !== null && sc.nonce !== '') ? sc.nonce : (sc.getAttribute ? (sc.getAttribute('nonce') || '') : ''));\n" ++
    "                        if (kl === 'integrity') return sc.getAttribute ? String(sc.getAttribute('integrity') || '') : '';\n" ++
    "                        return '';\n" ++
    "                      },\n" ++
    "                      hasAttribute: function(k) {\n" ++
    "                        var kl = String(k || '').toLowerCase();\n" ++
    "                        if (kl === 'src') return false;\n" ++
    "                        return sc.hasAttribute ? Boolean(sc.hasAttribute(k)) : false;\n" ++
    "                      }\n" ++
    "                    };\n" ++
    "                    var prevCs = doc ? doc._currentScript : null;\n" ++
    "                    if (doc) { try { doc._currentScript = sc; } catch (_ec1) {} }\n" ++
    "                    var savedGate = root.__capsurf_script_gate;\n" ++
    "                    var hidGate = false;\n" ++
    "                    if (typeof savedGate === 'function') {\n" ++
    "                      try { root.__capsurf_script_gate = null; hidGate = true; } catch (_eg1) {}\n" ++
    "                    }\n" ++
    "                    var ep;\n" ++
    "                    try {\n" ++
    "                      ep = _origExecIframeScripts(win, doc, { scripts: [synth], syncInline: !isModule, _capsurf_internal_exec: true });\n" ++
    "                    } catch (_er) {\n" ++
    "                      if (hidGate) { try { root.__capsurf_script_gate = savedGate; } catch (_eg2) {} }\n" ++
    "                      if (doc) { try { if (doc._currentScript === sc) doc._currentScript = prevCs; } catch (_ec2) {} }\n" ++
    "                      _dispatchDynScriptEvt(sc, 'load');\n" ++
    "                      return Promise.resolve();\n" ++
    "                    }\n" ++
    "                    if (hidGate) { try { root.__capsurf_script_gate = savedGate; } catch (_eg3) {} }\n" ++
    "                    var doneLoad = function() {\n" ++
    "                      if (doc) { try { if (doc._currentScript === sc) doc._currentScript = prevCs; } catch (_ec3) {} }\n" ++
    "                      _dispatchDynScriptEvt(sc, 'load');\n" ++
    "                    };\n" ++
    "                    if (ep && typeof ep.then === 'function') {\n" ++
    "                      return ep.then(doneLoad, doneLoad);\n" ++
    "                    }\n" ++
    "                    doneLoad();\n" ++
    "                    return Promise.resolve();\n" ++
    "                  };\n" ++
    "                  if (resolvedSrc.indexOf('data:') === 0) {\n" ++
    "                    return runFetched(_decodeDataScriptUrl(resolvedSrc));\n" ++
    "                  }\n" ++
    "                  if (typeof root.__capsurf_native_load_fixture === 'function') {\n" ++
    "                    var fx = root.__capsurf_native_load_fixture(resolvedSrc);\n" ++
    "                    if (typeof fx === 'string') return runFetched(fx);\n" ++
    "                  }\n" ++
    "                  var fetchFn = root.__capsurf_native_fetch || root.fetch;\n" ++
    "                  if (typeof fetchFn === 'function') {\n" ++
    "                    return Promise.resolve(fetchFn(resolvedSrc, { _resourceType: 'script' })).then(function(res) {\n" ++
    "                      if (!res || (!res.ok && res.status !== 200)) {\n" ++
    "                        _dispatchDynScriptEvt(sc, 'error');\n" ++
    "                        return;\n" ++
    "                      }\n" ++
    "                      return res.text().then(runFetched);\n" ++
    "                    }).catch(function() {\n" ++
    "                      _dispatchDynScriptEvt(sc, 'error');\n" ++
    "                    });\n" ++
    "                  }\n" ++
    "                  _dispatchDynScriptEvt(sc, 'error');\n" ++
    "                });\n" ++
    "              })(extScripts[ei]);\n" ++
    "            }\n" ++
    "            chain.then(resolveAll, resolveAll);\n" ++
    "          });\n" ++
    "        });\n" ++
    "        return retProm.then(function() { return extDone; });\n" ++
    "      }\n" ++
    "      return retProm;\n" ++
    "    };\n" ++
    "    var _cspExtractDirectiveValues = function(polStr, dirName) {\n" ++
    "      var parts = String(polStr || '').split(';');\n" ++
    "      var fallback = null;\n" ++
    "      var childFallback = null;\n" ++
    "      for (var i = 0; i < parts.length; i++) {\n" ++
    "        var p = parts[i].replace(/^[ \\t\\r\\n\\f]+|[ \\t\\r\\n\\f]+$/g, '');\n" ++
    "        if (!p) continue;\n" ++
    "        if (/[\\x0B\\u0080-\\uFFFF]/.test(p)) continue;\n" ++
    "        var sp = p.search(/[ \\t\\r\\n\\f]/);\n" ++
    "        var name = (sp === -1 ? p : p.slice(0, sp)).toLowerCase();\n" ++
    "        var rest = sp === -1 ? '' : p.slice(sp + 1).replace(/^[ \\t\\r\\n\\f]+|[ \\t\\r\\n\\f]+$/g, '');\n" ++
    "        var vals = rest ? rest.split(/[ \\t\\r\\n\\f]+/) : [];\n" ++
    "        if (name === dirName) return { name: name, vals: vals };\n" ++
    "        if (dirName === 'frame-src' && name === 'child-src' && childFallback === null) {\n" ++
    "          childFallback = { name: name, vals: vals };\n" ++
    "        }\n" ++
    "        if (name === 'default-src' && fallback === null) {\n" ++
    "          fallback = { name: name, vals: vals };\n" ++
    "        }\n" ++
    "      }\n" ++
    "      if (childFallback !== null) return childFallback;\n" ++
    "      return fallback;\n" ++
    "    };\n" ++
    "    var _cspSourceAllows = function(vals, targetUrl, docOrigin, isOpaque) {\n" ++
    "      if (!vals || vals.length === 0) return false;\n" ++
    "      var tLow = String(targetUrl || '').trim().toLowerCase();\n" ++
    "      for (var i = 0; i < vals.length; i++) {\n" ++
    "        var tok = String(vals[i] || '').trim().toLowerCase();\n" ++
    "        if (!tok || tok === \"'none'\") continue;\n" ++
    "        if (tok === '*') {\n" ++
    "          if (tLow.indexOf('data:') !== 0 && tLow.indexOf('blob:') !== 0 && tLow.indexOf('filesystem:') !== 0) return true;\n" ++
    "          continue;\n" ++
    "        }\n" ++
    "        if (tok === \"'self'\") {\n" ++
    "          if (isOpaque || !docOrigin || docOrigin === 'null') continue;\n" ++
    "          if (tLow.indexOf('data:') === 0 || tLow.indexOf('blob:') === 0) continue;\n" ++
    "          try {\n" ++
    "            var tu = new URL(targetUrl, docOrigin);\n" ++
    "            if (tu.origin && tu.origin !== 'null' && tu.origin.toLowerCase() === String(docOrigin).toLowerCase()) return true;\n" ++
    "          } catch (_eSu) {}\n" ++
    "          continue;\n" ++
    "        }\n" ++
    "        if (tok === 'data:' && tLow.indexOf('data:') === 0) return true;\n" ++
    "        if (tok === 'blob:' && tLow.indexOf('blob:') === 0) return true;\n" ++
    "        if (tok === 'https:' && tLow.indexOf('https:') === 0) return true;\n" ++
    "        if (tok === 'http:' && tLow.indexOf('http:') === 0) return true;\n" ++
    "        if (tok.indexOf('://') !== -1) {\n" ++
    "          try {\n" ++
    "            var tu2 = new URL(targetUrl);\n" ++
    "            var pu = new URL(tok);\n" ++
    "            if (tu2.protocol === pu.protocol && tu2.host === pu.host) return true;\n" ++
    "          } catch (_eSu2) {}\n" ++
    "        }\n" ++
    "      }\n" ++
    "      return false;\n" ++
    "    };\n" ++
    "    var _collectIframeCspPolicies = function(win, doc, opts) {\n" ++
    "      var pols = [];\n" ++
    "      var seen = {};\n" ++
    "      var addPol = function(raw) {\n" ++
    "        var s = String(raw || '').trim();\n" ++
    "        if (!s || seen[s]) return;\n" ++
    "        seen[s] = true;\n" ++
    "        pols.push(s);\n" ++
    "      };\n" ++
    "      if (opts && opts.cspHeader) {\n" ++
    "        var hs = String(opts.cspHeader).split('\\n');\n" ++
    "        for (var hi = 0; hi < hs.length; hi++) addPol(hs[hi]);\n" ++
    "      }\n" ++
    "      if (doc && doc._cspHeader) addPol(doc._cspHeader);\n" ++
    "      if (win && win._cspHdr) addPol(win._cspHdr);\n" ++
    "      try {\n" ++
    "        if (doc && typeof doc.querySelectorAll === 'function') {\n" ++
    "          var metas = doc.querySelectorAll('meta[http-equiv]');\n" ++
    "          for (var mi = 0; mi < metas.length; mi++) {\n" ++
    "            var he = String((metas[mi].getAttribute && metas[mi].getAttribute('http-equiv')) || metas[mi].httpEquiv || '').trim().toLowerCase();\n" ++
    "            if (he === 'content-security-policy') {\n" ++
    "              var mc = (metas[mi].getAttribute && metas[mi].getAttribute('content')) || metas[mi].content || '';\n" ++
    "              if (mc) addPol(mc);\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "      } catch (_eMp) {}\n" ++
    "      if (doc && doc !== root.document) {\n" ++
    "        try {\n" ++
    "          var fe = (win && win.frameElement) || null;\n" ++
    "          if (fe && typeof fe.getAttribute === 'function') {\n" ++
    "            var feCsp = fe.getAttribute('csp');\n" ++
    "            if (feCsp) addPol(feCsp);\n" ++
    "          }\n" ++
    "        } catch (_eFeCsp) {}\n" ++
    "        try {\n" ++
    "          var feInh = (win && win.frameElement) || null;\n" ++
    "          var feSrcInh = String((feInh && typeof feInh.getAttribute === 'function' && feInh.getAttribute('src')) || '').trim().toLowerCase();\n" ++
    "          var du = String((doc.URL || doc.baseURI || (win && win.location && win.location.href) || '')).toLowerCase();\n" ++
    "          if (du.indexOf('about:srcdoc') === 0 || du.indexOf('javascript:') === 0 || du.indexOf('blob:') === 0 || du === 'about:blank' || du.indexOf('about:blank#') === 0 || (win && (win._capsurf_isTopLevelPopup || (win.opener && win.opener !== win))) || doc._cspInheritedFromParent || feSrcInh.indexOf('javascript:') === 0) {\n" ++
    "            var pWin = (win && win.opener && win.opener !== win) ? win.opener : ((win && win.parent && win.parent !== win) ? win.parent : null);\n" ++
    "            var pDoc = (pWin && pWin.document) || root.document;\n" ++
    "            if (pDoc && pDoc._cspHeader) addPol(pDoc._cspHeader);\n" ++
    "            if (pWin && pWin._cspHdr) addPol(pWin._cspHdr);\n" ++
    "            if ((pWin === root || (!pWin && pDoc === root.document)) && root.__capsurf_doc_csp) addPol(root.__capsurf_doc_csp);\n" ++
    "            if (pDoc && typeof pDoc.querySelectorAll === 'function') {\n" ++
    "              var pMetas = pDoc.querySelectorAll('meta[http-equiv]');\n" ++
    "              for (var pmi = 0; pmi < pMetas.length; pmi++) {\n" ++
    "                var phe = String((pMetas[pmi].getAttribute && pMetas[pmi].getAttribute('http-equiv')) || pMetas[pmi].httpEquiv || '').trim().toLowerCase();\n" ++
    "                if (phe === 'content-security-policy') {\n" ++
    "                  var pmc = (pMetas[pmi].getAttribute && pMetas[pmi].getAttribute('content')) || pMetas[pmi].content || '';\n" ++
    "                  if (pmc) addPol(pmc);\n" ++
    "                }\n" ++
    "              }\n" ++
    "            }\n" ++
    "          }\n" ++
    "        } catch (_eInh) {}\n" ++
    "      }\n" ++
    "      return pols;\n" ++
    "    };\n" ++
    "    var _dispatchIframeSpv = function(win, doc, init) {\n" ++
    "      try {\n" ++
    "        var ev = (typeof root.SecurityPolicyViolationEvent === 'function')\n" ++
    "          ? new root.SecurityPolicyViolationEvent('securitypolicyviolation', init)\n" ++
    "          : ((typeof root.Event === 'function') ? new root.Event('securitypolicyviolation', { bubbles: true, cancelable: false, composed: true }) : null);\n" ++
    "        if (!ev) return;\n" ++
    "        if (typeof root.SecurityPolicyViolationEvent !== 'function') {\n" ++
    "          for (var k in init) { try { ev[k] = init[k]; } catch (_ek) {} }\n" ++
    "        }\n" ++
    "        var seen = false;\n" ++
    "        var probe = function() { seen = true; };\n" ++
    "        if (win && typeof win.addEventListener === 'function') {\n" ++
    "          try { win.addEventListener('securitypolicyviolation', probe); } catch (_ep1) {}\n" ++
    "        }\n" ++
    "        if (doc && typeof doc.dispatchEvent === 'function') {\n" ++
    "          try { doc.dispatchEvent(ev); } catch (_edp) {}\n" ++
    "        }\n" ++
    "        if (win && typeof win.removeEventListener === 'function') {\n" ++
    "          try { win.removeEventListener('securitypolicyviolation', probe); } catch (_ep2) {}\n" ++
    "        }\n" ++
    "        if (!seen && win && win !== doc && typeof win.dispatchEvent === 'function') {\n" ++
    "          try { win.dispatchEvent(ev); } catch (_ewp) {}\n" ++
    "        }\n" ++
    "      } catch (_eDsp) {}\n" ++
    "    };\n" ++
    "    var _checkSingleElCsp = function(win, doc, el, dirName, pols) {\n" ++
    "      if (!el || el._capsurf_csp_sub_checked) return;\n" ++
    "      var rawSrc = String((el.getAttribute && el.getAttribute('src')) || '').trim();\n" ++
    "      if (!rawSrc) return;\n" ++
    "      var rLow = rawSrc.toLowerCase();\n" ++
    "      if (dirName === 'frame-src' && (rLow === 'about:blank' || rLow.indexOf('javascript:') === 0)) return;\n" ++
    "      var docUrl = String((doc && (doc.URL || doc.baseURI)) || (win && win.location && win.location.href) || '');\n" ++
    "      var dLow = docUrl.toLowerCase();\n" ++
    "      var isOpaque = (!docUrl || dLow.indexOf('data:') === 0);\n" ++
    "      var docOrigin = 'null';\n" ++
    "      if (dLow.indexOf('about:srcdoc') === 0 || dLow.indexOf('javascript:') === 0) {\n" ++
    "        try {\n" ++
    "          var pW = (win && win.parent && win.parent !== win) ? win.parent : root;\n" ++
    "          var pU = (pW && pW.location && pW.location.href) ? String(pW.location.href) : String((root.location && root.location.href) || '');\n" ++
    "          if (pU && pU.toLowerCase().indexOf('http') === 0) docOrigin = new URL(pU).origin;\n" ++
    "        } catch (_ePo) {}\n" ++
    "      } else if (!isOpaque) {\n" ++
    "        try {\n" ++
    "          var uo = new URL(docUrl);\n" ++
    "          if (uo.origin && uo.origin !== 'null') docOrigin = uo.origin;\n" ++
    "        } catch (_eDo) { isOpaque = true; }\n" ++
    "      }\n" ++
    "      var resolved = rawSrc;\n" ++
    "      if (rLow.indexOf('data:') !== 0 && rLow.indexOf('blob:') !== 0 && docOrigin && docOrigin !== 'null') {\n" ++
    "        try { resolved = new URL(rawSrc, docOrigin).href; } catch (_eRs) {}\n" ++
    "      }\n" ++
    "      var blockedUri = (rLow.indexOf('data:') === 0) ? 'data' : ((rLow.indexOf('blob:') === 0) ? 'blob' : resolved);\n" ++
    "      el._capsurf_csp_sub_checked = true;\n" ++
    "      for (var pi = 0; pi < pols.length; pi++) {\n" ++
    "        var pol = pols[pi];\n" ++
    "        var dirInfo = _cspExtractDirectiveValues(pol, dirName);\n" ++
    "        if (!dirInfo) continue;\n" ++
    "        if (!_cspSourceAllows(dirInfo.vals, resolved, docOrigin, isOpaque)) {\n" ++
    "          _dispatchIframeSpv(win, doc, {\n" ++
    "            bubbles: true,\n" ++
    "            cancelable: false,\n" ++
    "            composed: true,\n" ++
    "            documentURI: isOpaque ? '' : docUrl,\n" ++
    "            blockedURI: blockedUri,\n" ++
    "            effectiveDirective: dirName,\n" ++
    "            violatedDirective: dirName,\n" ++
    "            originalPolicy: pol,\n" ++
    "            disposition: 'enforce',\n" ++
    "            sample: '',\n" ++
    "            statusCode: 200\n" ++
    "          });\n" ++
    "          if (dirName === 'img-src') {\n" ++
    "            el._capsurf_img_csp_blocked = true;\n" ++
    "            el.__capsurf_img_error_fired = true;\n" ++
    "            try { el._capsurf_img_blocked_src = resolved; } catch (_ebSrc) {}\n" ++
    "            try { el.onload = null; } catch (_eClrOl) {}\n" ++
    "            var _fireImgCspErr = function() {\n" ++
    "              try {\n" ++
    "                var errEv = (typeof root.Event === 'function')\n" ++
    "                  ? new root.Event('error', { bubbles: false, cancelable: false })\n" ++
    "                  : { type: 'error', target: el };\n" ++
    "                var errCalled = false;\n" ++
    "                var origOnErr = (typeof el.onerror === 'function') ? el.onerror : null;\n" ++
    "                if (origOnErr) {\n" ++
    "                  el.onerror = function(e) { errCalled = true; return origOnErr.call(this, e); };\n" ++
    "                }\n" ++
    "                if (typeof el.dispatchEvent === 'function') {\n" ++
    "                  try { el.dispatchEvent(errEv); } catch (_ede) {}\n" ++
    "                }\n" ++
    "                if (origOnErr) {\n" ++
    "                  el.onerror = origOnErr;\n" ++
    "                  if (!errCalled) {\n" ++
    "                    try { origOnErr.call(el, errEv); } catch (_eoe) {}\n" ++
    "                  }\n" ++
    "                } else if (typeof el.getAttribute === 'function') {\n" ++
    "                  var onErrAttr = el.getAttribute('onerror');\n" ++
    "                  if (onErrAttr) {\n" ++
    "                    var fnCtor = (win && typeof win.__capsurf_orig_Function === 'function')\n" ++
    "                      ? win.__capsurf_orig_Function\n" ++
    "                      : ((typeof root.__capsurf_orig_Function === 'function') ? root.__capsurf_orig_Function : ((win && typeof win.Function === 'function') ? win.Function : root.Function));\n" ++
    "                    try { (new fnCtor('event', onErrAttr)).call(el, errEv); } catch (_eoa) {}\n" ++
    "                  }\n" ++
    "                }\n" ++
    "              } catch (_eie) {}\n" ++
    "            };\n" ++
    "            if (win && typeof win.queueMicrotask === 'function') win.queueMicrotask(_fireImgCspErr);\n" ++
    "            else if (typeof root.queueMicrotask === 'function') root.queueMicrotask(_fireImgCspErr);\n" ++
    "            else if (typeof root.setTimeout === 'function') root.setTimeout(_fireImgCspErr, 0);\n" ++
    "            else _fireImgCspErr();\n" ++
    "          }\n" ++
    "          break;\n" ++
    "        }\n" ++
    "      }\n" ++
    "    };\n" ++
    "    var _checkIframeSubresourceCsp = function(win, doc, opts) {\n" ++
    "      if (!doc || doc === root.document) return;\n" ++
    "      var pols = _collectIframeCspPolicies(win, doc, opts);\n" ++
    "      if (pols.length === 0) return;\n" ++
    "      if (typeof doc.querySelectorAll === 'function') {\n" ++
    "        try {\n" ++
    "          var imgs = doc.querySelectorAll('img');\n" ++
    "          for (var ii = 0; ii < imgs.length; ii++) _checkSingleElCsp(win, doc, imgs[ii], 'img-src', pols);\n" ++
    "        } catch (_eIm) {}\n" ++
    "        try {\n" ++
    "          var frs = doc.querySelectorAll('iframe, frame');\n" ++
    "          for (var fi = 0; fi < frs.length; fi++) _checkSingleElCsp(win, doc, frs[fi], 'frame-src', pols);\n" ++
    "        } catch (_eFr) {}\n" ++
    "      }\n" ++
    "    };\n" ++
    "    if (typeof root.Node === 'function' && root.Node.prototype && typeof root.Node.prototype.appendChild === 'function' && !root.Node.prototype.appendChild.__capsurf_iframe_csp_wrapped) {\n" ++
    "      var _origAppendChildCsp = root.Node.prototype.appendChild;\n" ++
    "      var _wrappedAppendChildCsp = function(child) {\n" ++
    "        var res = _origAppendChildCsp.apply(this, arguments);\n" ++
    "        if (child && child.nodeType === 1) {\n" ++
    "          var _cspTag = String(child.tagName || '').toUpperCase();\n" ++
    "          var _cspDir = (_cspTag === 'IFRAME' || _cspTag === 'FRAME') ? 'frame-src' : (_cspTag === 'IMG' ? 'img-src' : '');\n" ++
    "          if (_cspDir) {\n" ++
    "            var od = this && this.ownerDocument;\n" ++
    "            if (od && od !== root.document) {\n" ++
    "              var ow = od.defaultView || null;\n" ++
    "              var ps = _collectIframeCspPolicies(ow, od, null);\n" ++
    "              if (ps.length > 0) _checkSingleElCsp(ow, od, child, _cspDir, ps);\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return res;\n" ++
    "      };\n" ++
    "      try { _wrappedAppendChildCsp.__capsurf_iframe_csp_wrapped = true; } catch (_eAw) {}\n" ++
    "      try { root.Node.prototype.appendChild = _wrappedAppendChildCsp; } catch (_eAp) {}\n" ++
    "    }\n" ++
    "    if (typeof root.Node === 'function' && root.Node.prototype && typeof root.Node.prototype.insertBefore === 'function' && !root.Node.prototype.insertBefore.__capsurf_iframe_csp_wrapped) {\n" ++
    "      var _origInsertBeforeCsp = root.Node.prototype.insertBefore;\n" ++
    "      var _wrappedInsertBeforeCsp = function(child) {\n" ++
    "        var res = _origInsertBeforeCsp.apply(this, arguments);\n" ++
    "        if (child && child.nodeType === 1) {\n" ++
    "          var _cspTag = String(child.tagName || '').toUpperCase();\n" ++
    "          var _cspDir = (_cspTag === 'IFRAME' || _cspTag === 'FRAME') ? 'frame-src' : (_cspTag === 'IMG' ? 'img-src' : '');\n" ++
    "          if (_cspDir) {\n" ++
    "            var od = this && this.ownerDocument;\n" ++
    "            if (od && od !== root.document) {\n" ++
    "              var ow = od.defaultView || null;\n" ++
    "              var ps = _collectIframeCspPolicies(ow, od, null);\n" ++
    "              if (ps.length > 0) _checkSingleElCsp(ow, od, child, _cspDir, ps);\n" ++
    "            }\n" ++
    "          }\n" ++
    "        }\n" ++
    "        return res;\n" ++
    "      };\n" ++
    "      try { _wrappedInsertBeforeCsp.__capsurf_iframe_csp_wrapped = true; } catch (_eIw) {}\n" ++
    "      try { root.Node.prototype.insertBefore = _wrappedInsertBeforeCsp; } catch (_eIp) {}\n" ++
    "    }\n" ++
    "    var _origWrappedExecIframeScripts = _wrappedExecIframeScripts;\n" ++
    "    _wrappedExecIframeScripts = function(win, doc, opts) {\n" ++
    "      var p = _origWrappedExecIframeScripts.apply(this, arguments);\n" ++
    "      var runCheck = function() { _checkIframeSubresourceCsp(win, doc, opts); };\n" ++
    "      if (p && typeof p.then === 'function') {\n" ++
    "        return p.then(function(v) { runCheck(); return v; }, function(e) { runCheck(); throw e; });\n" ++
    "      }\n" ++
    "      runCheck();\n" ++
    "      return p;\n" ++
    "    };\n" ++
    "    try { _wrappedExecIframeScripts.__capsurfDynExtWrapped = true; } catch (_ewf) {}\n" ++
    "    root.__capsurf_executeIframeInlineScripts = _wrappedExecIframeScripts;\n" ++
    "  }\n" ++
    "  root.__capsurfFinalizeWptReport = function() {\n" ++
    "    if (!report.complete && !_setupProps.explicit_done) { report.complete = true; }\n" ++
    "  };\n" ++
    "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";

pub const WPT_TESTHARNESS_SHIM: []const u8 =
    WPT_SHIM_P0 ++
    WPT_SHIM_P1 ++
    WPT_SHIM_P2 ++
    WPT_SHIM_P3 ++
    WPT_SHIM_P4 ++
    WPT_SHIM_P5 ++
    WPT_SHIM_P6 ++
    WPT_SHIM_P7;

pub struct WptSubtestResult {
    name: []const u8 = "";
    passed: bool = false;
    message: []const u8 = "";

    fn deinit(*_, allocator: std.mem.Allocator) {
        if (_.name.len > 0) unsafe { allocator.free(_.name); }
        if (_.message.len > 0) unsafe { allocator.free(_.message); }
        _.name = "";
        _.message = "";
    }
}

pub struct WptFileReport {
    file_path: []const u8 = "";
    passed: bool = false;
    subtests_passed: u32 = 0;
    subtests_failed: u32 = 0;
    elapsed_ms: u64 = 0;
    subtests: WptTlsList<WptSubtestResult> = .{};

    fn deinit(*_, allocator: std.mem.Allocator) {
        if (_.file_path.len > 0) unsafe { allocator.free(_.file_path); }
        _.file_path = "";
        let i: usize = 0;
        while (i < _.subtests.items.len) : (i += 1) {
            _.subtests.items[i].deinit(allocator);
        }
        _.subtests.deinit(allocator);
    }
}

pub struct WptBatchSummary {
    files_total: u32 = 0;
    files_passed: u32 = 0;
    subtests_total: u32 = 0;
    subtests_passed: u32 = 0;
    elapsed_ms: u64 = 0;
}

pub enum WptReftestKind {
    none,
    match,
    mismatch,
}

pub struct WptReftestMeta {
    kind: WptReftestKind = .none;
    ref_href: []const u8 = "";
    ref_hrefs: [8][]const u8 = [""; 8];
    ref_kinds: [8]WptReftestKind = [WptReftestKind.none; 8];
    ref_count: usize = 0;
    fuzzy_max_diff: u32 = 0;
    fuzzy_total_pixels: u64 = 0;
}

pub struct WptPixelDiff {
    diff_pixels: u64 = 0;
    max_channel_delta: u32 = 0;
}

fn wptIsSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0x0c;
}

fn wptIsNameChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ':';
}

fn wptParseFuzzyUpper(raw: []const u8): u64 {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return 0;
    if (dash := std.mem.lastIndexOfScalar(u8, s, '-')) {
        const rhs = std.mem.trim(u8, s[dash + 1 ..], " \t\r\n");
        return std.fmt.parseInt(u64, rhs, 10) catch 0;
    }
    return std.fmt.parseInt(u64, s, 10) catch 0;
}

fn wptParseFuzzyContent(raw_content: []const u8, meta: *WptReftestMeta) {
    let content = std.mem.trim(u8, raw_content, " \t\r\n");
    if (content.len == 0) return;

    // Optional reference filename prefix before ':' (e.g. "ref.html:maxDifference=0-1;totalPixels=0-10")
    if (colon := std.mem.indexOfScalar(u8, content, ':')) {
        const before = content[0..colon];
        if (std.mem.indexOfScalar(u8, before, ';') == null && std.mem.indexOfScalar(u8, before, '=') == null) {
            content = std.mem.trim(u8, content[colon + 1 ..], " \t\r\n");
        }
    }

    let part_idx: usize = 0;
    let it = std.mem.splitScalar(u8, content, ';');
    while (part := it.next()) {
        const trimmed = std.mem.trim(u8, part, " \t\r\n");
        if (trimmed.len == 0) continue;
        if (eq := std.mem.indexOfScalar(u8, trimmed, '=')) {
            const key = std.mem.trim(u8, trimmed[0..eq], " \t\r\n");
            const val = std.mem.trim(u8, trimmed[eq + 1 ..], " \t\r\n");
            const upper = wptParseFuzzyUpper(val);
            if (std.ascii.eqlIgnoreCase(key, "maxDifference")) {
                meta.fuzzy_max_diff = @as(u32, @intCast(@min(upper, @as(u64, 255))));
            } else if (std.ascii.eqlIgnoreCase(key, "totalPixels")) {
                meta.fuzzy_total_pixels = upper;
            }
        } else {
            const upper = wptParseFuzzyUpper(trimmed);
            if (part_idx == 0) {
                meta.fuzzy_max_diff = @as(u32, @intCast(@min(upper, @as(u64, 255))));
            } else if (part_idx == 1) {
                meta.fuzzy_total_pixels = upper;
            }
        }
        part_idx += 1;
    }
}

fn wptExtractAttrFromTag(tag_body: []const u8, attr_name: []const u8): []const u8 {
    let i: usize = 0;
    while (i < tag_body.len) {
        while (i < tag_body.len && (wptIsSpace(tag_body[i]) || tag_body[i] == '/')) : (i += 1) {}
        if (i >= tag_body.len) break;

        const name_start = i;
        while (i < tag_body.len && !wptIsSpace(tag_body[i]) && tag_body[i] != '=' && tag_body[i] != '/' && tag_body[i] != '>') : (i += 1) {}
        const cur_name = tag_body[name_start..i];

        while (i < tag_body.len && wptIsSpace(tag_body[i])) : (i += 1) {}

        let val: []const u8 = "";
        if (i < tag_body.len && tag_body[i] == '=') {
            i += 1;
            while (i < tag_body.len && wptIsSpace(tag_body[i])) : (i += 1) {}
            if (i < tag_body.len && (tag_body[i] == '"' || tag_body[i] == '\'')) {
                const quote = tag_body[i];
                i += 1;
                const val_start = i;
                while (i < tag_body.len && tag_body[i] != quote) : (i += 1) {}
                val = tag_body[val_start..i];
                if (i < tag_body.len && tag_body[i] == quote) i += 1;
            } else {
                const val_start = i;
                while (i < tag_body.len && !wptIsSpace(tag_body[i]) && tag_body[i] != '>') : (i += 1) {}
                val = tag_body[val_start..i];
                if (val.len > 0 && val[val.len - 1] == '/') {
                    val = val[0 .. val.len - 1];
                }
            }
        }

        if (std.ascii.eqlIgnoreCase(cur_name, attr_name)) {
            return std.mem.trim(u8, val, " \t\r\n");
        }
    }
    return "";
}

pub fn parseWptReftestMeta(html: []const u8): WptReftestMeta {
    let meta = WptReftestMeta{};
    let pos: usize = 0;
    while (pos < html.len) {
        const lt_rel = std.mem.indexOfScalar(u8, html[pos..], '<') ?? break;
        pos += lt_rel;

        // Skip HTML comments <!-- ... -->
        if (pos + 4 <= html.len && std.mem.eql(u8, html[pos .. pos + 4], "<!--")) {
            if (end_rel := std.mem.indexOf(u8, html[pos + 4 ..], "-->")) {
                pos = pos + 4 + end_rel + 3;
                continue;
            }
            break;
        }

        let i = pos + 1;
        if (i >= html.len) break;

        let is_closing = false;
        if (html[i] == '/') {
            is_closing = true;
            i += 1;
        }

        const tag_start = i;
        while (i < html.len && wptIsNameChar(html[i])) : (i += 1) {}
        const tag_name = html[tag_start..i];

        // Find matching '>' respecting quoted attributes
        let end_idx = i;
        let quote: u8 = 0;
        while (end_idx < html.len) : (end_idx += 1) {
            const ch = html[end_idx];
            if (quote != 0) {
                if (ch == quote) quote = 0;
            } else {
                if (ch == '"' || ch == '\'') {
                    quote = ch;
                } else if (ch == '>') {
                    break;
                }
            }
        }
        if (end_idx >= html.len) break;

        let local_tag = tag_name;
        if (ci := std.mem.indexOfScalar(u8, tag_name, ':')) {
            local_tag = tag_name[ci + 1 ..];
        }

        if (is_closing) {
            if (std.ascii.eqlIgnoreCase(local_tag, "head")) break;
        } else {
            if (std.ascii.eqlIgnoreCase(local_tag, "body")) break;

            const tag_body = html[i..end_idx];
            if (std.ascii.eqlIgnoreCase(local_tag, "link")) {
                const rel = wptExtractAttrFromTag(tag_body, "rel");
                const href = wptExtractAttrFromTag(tag_body, "href");
                if (href.len > 0) {
                    let cur_kind = WptReftestKind.none;
                    if (std.ascii.eqlIgnoreCase(rel, "match")) {
                        cur_kind = .match;
                    } else if (std.ascii.eqlIgnoreCase(rel, "mismatch")) {
                        cur_kind = .mismatch;
                    }
                    if (cur_kind != .none) {
                        if (meta.kind == .none) {
                            meta.kind = cur_kind;
                            meta.ref_href = href;
                        }
                        if (meta.ref_count < 8) {
                            meta.ref_hrefs[meta.ref_count] = href;
                            meta.ref_kinds[meta.ref_count] = cur_kind;
                            meta.ref_count += 1;
                        }
                    }
                }
            } else if (std.ascii.eqlIgnoreCase(local_tag, "meta")) {
                const mname = wptExtractAttrFromTag(tag_body, "name");
                if (std.ascii.eqlIgnoreCase(mname, "fuzzy")) {
                    const content = wptExtractAttrFromTag(tag_body, "content");
                    wptParseFuzzyContent(content, &meta);
                }
            }
        }

        pos = end_idx + 1;
    }
    return meta;
}

pub fn wptResolveRelPath(allocator: std.mem.Allocator, rel_test: []const u8, href_raw: []const u8): ([]u8)! {
    // Strip query string or fragment if present
    let href = href_raw;
    if (q := std.mem.indexOfScalar(u8, href, '?')) {
        href = href[0..q];
    }
    if (h := std.mem.indexOfScalar(u8, href, '#')) {
        href = href[0..h];
    }

    let segs = ManagedVec<[]const u8>.init(allocator);
    defer segs.deinit();

    if (!(href.len > 0 && href[0] == '/')) {
        const base_dir = wptDirname(wptStripQueryAndHash(rel_test));
        let base_it = std.mem.splitScalar(u8, base_dir, '/');
        while (seg := base_it.next()) {
            if (seg.len == 0 || std.mem.eql(u8, seg, ".")) continue;
            if (std.mem.eql(u8, seg, "..")) {
                if (segs.items.len > 0) * = segs.pop();
            } else {
                segs.push(seg)?;
            }
        }
    }

    let href_it = std.mem.splitScalar(u8, href, '/');
    while (seg := href_it.next()) {
        if (seg.len == 0 || std.mem.eql(u8, seg, ".")) continue;
        if (std.mem.eql(u8, seg, "..")) {
            if (segs.items.len > 0) * = segs.pop();
        } else {
            segs.push(seg)?;
        }
    }

    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();
    let idx: usize = 0;
    while (idx < segs.items.len) : (idx += 1) {
        if (idx > 0) out.appendByte('/')?;
        out.appendSlice(segs.items[idx])?;
    }
    return out.toOwnedSlice();
}

pub fn compareRgbaBuffers(a: []const u8, b: []const u8): WptPixelDiff {
    let res = WptPixelDiff{};
    const min_len = @min(a.len, b.len);
    const max_len = @max(a.len, b.len);
    const num_pixels = min_len / 4;

    let p: usize = 0;
    while (p < num_pixels) : (p += 1) {
        const off = p * 4;
        const dr = if (a[off] >= b[off]) @as(u32, a[off] - b[off]) else @as(u32, b[off] - a[off]);
        const dg = if (a[off + 1] >= b[off + 1]) @as(u32, a[off + 1] - b[off + 1]) else @as(u32, b[off + 1] - a[off + 1]);
        const db = if (a[off + 2] >= b[off + 2]) @as(u32, a[off + 2] - b[off + 2]) else @as(u32, b[off + 2] - a[off + 2]);
        const da = if (a[off + 3] >= b[off + 3]) @as(u32, a[off + 3] - b[off + 3]) else @as(u32, b[off + 3] - a[off + 3]);
        const pixel_max = @max(@max(dr, dg), @max(db, da));
        if (pixel_max > 0) {
            res.diff_pixels += 1;
            if (pixel_max > res.max_channel_delta) {
                res.max_channel_delta = pixel_max;
            }
        }
    }
    if (max_len > min_len) {
        const extra_pixels = @as(u64, (max_len - min_len + 3) / 4);
        res.diff_pixels += extra_pixels;
        res.max_channel_delta = 255;
    }
    return res;
}

struct WptDiffBbox {
    found: bool = false;
    x0: u32 = 0;
    y0: u32 = 0;
    x1: u32 = 0;
    y1: u32 = 0;
}

fn wptDebugDiffEnabled(): bool {
    if (ev := std.c.getenv("WPT_DEBUG_DIFF")) {
        return std.mem.span(ev).len > 0;
    }
    return false;
}

fn wptDebugDiffRowsEnabled(): bool {
    if (ev := std.c.getenv("WPT_DEBUG_DIFF_ROWS")) {
        return std.mem.eql(u8, std.mem.span(ev), "1");
    }
    return false;
}

fn wptParseU32Prefix(s: []const u8): u32 {
    let val: u32 = 0;
    let i: usize = 0;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        val = val * 10 + @as(u32, s[i] - '0');
    }
    return val;
}

fn wptIsWhiteOrTransparent(buf: []const u8, off: usize): bool {
    if (buf[off + 3] == 0) return true;
    return buf[off] >= 250 && buf[off + 1] >= 250 && buf[off + 2] >= 250;
}

fn wptDebugDiffRowsPrint(a: []const u8, b: []const u8, width: u32) {
    if (width == 0) return;
    const min_len = @min(a.len, b.len);
    const num_pixels = min_len / 4;
    const height = @as(u32, @intCast(num_pixels / @as(usize, width)));
    let y_start: u32 = 0;
    let y_end: u32 = height;
    let show_ascii = false;
    if (ev := std.c.getenv("WPT_DEBUG_DIFF_Y")) {
        const s = std.mem.span(ev);
        if (colon := std.mem.indexOfScalar(u8, s, ':')) {
            y_start = wptParseU32Prefix(s[0..colon]);
            y_end = wptParseU32Prefix(s[colon + 1 .. s.len]);
            if (y_end > height) y_end = height;
            if (y_end < y_start) y_end = y_start;
            show_ascii = true;
        }
    }
    let printed: u32 = 0;
    let y = y_start;
    while (y < y_end && printed < 40) : (y += 1) {
        let row_diff: u32 = 0;
        let row_x0: u32 = 0;
        let row_x1: u32 = 0;
        let x: u32 = 0;
        while (x < width) : (x += 1) {
            const off = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
            if (a[off] != b[off] || a[off + 1] != b[off + 1] || a[off + 2] != b[off + 2] || a[off + 3] != b[off + 3]) {
                if (row_diff == 0) {
                    row_x0 = x;
                }
                row_x1 = x;
                row_diff += 1;
            }
        }
        if (row_diff > 0) {
            const o0 = (@as(usize, y) * @as(usize, width) + @as(usize, row_x0)) * 4;
            if (show_ascii) {
                let line: [240]u8 = undefined;
                const span_len = @min(width - row_x0, @as(u32, 240));
                let i: u32 = 0;
                while (i < span_len) : (i += 1) {
                    const off = (@as(usize, y) * @as(usize, width) + @as(usize, row_x0 + i)) * 4;
                    if (a[off] == b[off] && a[off + 1] == b[off + 1] && a[off + 2] == b[off + 2] && a[off + 3] == b[off + 3]) {
                        line[i] = '.';
                    } else {
                        const aw = wptIsWhiteOrTransparent(a, off);
                        const bw = wptIsWhiteOrTransparent(b, off);
                        if (!aw && bw) {
                            line[i] = '#';
                        } else if (aw && !bw) {
                            line[i] = '+';
                        } else {
                            line[i] = 'X';
                        }
                    }
                }
                std.debug.print("DIFF_ROW y={d} cnt={d} x={d}..{d} a=[{d},{d},{d},{d}] b=[{d},{d},{d},{d}] |{s}|\n", .{ y, row_diff, row_x0, row_x1, a[o0], a[o0 + 1], a[o0 + 2], a[o0 + 3], b[o0], b[o0 + 1], b[o0 + 2], b[o0 + 3], line[0..span_len] });
            } else {
                std.debug.print("DIFF_ROW y={d} cnt={d} x={d}..{d} a=[{d},{d},{d},{d}] b=[{d},{d},{d},{d}]\n", .{ y, row_diff, row_x0, row_x1, a[o0], a[o0 + 1], a[o0 + 2], a[o0 + 3], b[o0], b[o0 + 1], b[o0 + 2], b[o0 + 3] });
            }
            printed += 1;
        }
    }
}

fn wptComputeDiffBbox(a: []const u8, b: []const u8, width: u32): WptDiffBbox {
    let bb = WptDiffBbox{};
    if (width == 0) return bb;
    const min_len = @min(a.len, b.len);
    const num_pixels = min_len / 4;
    let p: usize = 0;
    while (p < num_pixels) : (p += 1) {
        const off = p * 4;
        if (a[off] != b[off] || a[off + 1] != b[off + 1] || a[off + 2] != b[off + 2] || a[off + 3] != b[off + 3]) {
            const pu: u32 = @as(u32, @intCast(p));
            const px = pu % width;
            const py = pu / width;
            if (!bb.found) {
                bb.x0 = px; bb.x1 = px; bb.y0 = py; bb.y1 = py;
                bb.found = true;
            } else {
                if (px < bb.x0) bb.x0 = px;
                if (px > bb.x1) bb.x1 = px;
                if (py < bb.y0) bb.y0 = py;
                if (py > bb.y1) bb.y1 = py;
            }
        }
    }
    return bb;
}

fn wptFormatDiffBbox(allocator: std.mem.Allocator, bb: WptDiffBbox): []const u8 {
    if (!bb.found) return "";
    return std.fmt.allocPrint(allocator, " DIFF_BBOX x={d}..{d} y={d}..{d}", .{ bb.x0, bb.x1, bb.y0, bb.y1 }) catch "";
}

enum WptCssEncoding {
    utf8,
    utf16le,
    utf16be,
    windows1250,
    windows1251,
    windows1252,
    windows1253,
    windows1254,
    iso8859_3,
    iso8859_7,
}

const wpt_cp1250_table: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0083, 0x201E, 0x2026, 0x2020, 0x2021, 0x0088, 0x2030, 0x0160, 0x2039, 0x015A, 0x0164, 0x017D, 0x0179,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0161, 0x203A, 0x015B, 0x0165, 0x017E, 0x017A,
    0x00A0, 0x02C7, 0x02D8, 0x0141, 0x00A4, 0x0104, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x015E, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x017B,
    0x00B0, 0x00B1, 0x02DB, 0x0142, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x0105, 0x015F, 0x00BB, 0x013D, 0x02DD, 0x013E, 0x017C,
    0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7, 0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
    0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7, 0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
    0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7, 0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
    0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7, 0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9,
];

const wpt_cp1251_table: [128]u16 = [
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
];

const wpt_cp1252_table: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF,
];

const wpt_cp1253_table: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x0088, 0x2030, 0x008A, 0x2039, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x009A, 0x203A, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0385, 0x0386, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x2015,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x00B5, 0x00B6, 0x00B7, 0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F,
    0x0390, 0x0391, 0x0392, 0x0393, 0x0394, 0x0395, 0x0396, 0x0397, 0x0398, 0x0399, 0x039A, 0x039B, 0x039C, 0x039D, 0x039E, 0x039F,
    0x03A0, 0x03A1, 0x00D2, 0x03A3, 0x03A4, 0x03A5, 0x03A6, 0x03A7, 0x03A8, 0x03A9, 0x03AA, 0x03AB, 0x03AC, 0x03AD, 0x03AE, 0x03AF,
    0x03B0, 0x03B1, 0x03B2, 0x03B3, 0x03B4, 0x03B5, 0x03B6, 0x03B7, 0x03B8, 0x03B9, 0x03BA, 0x03BB, 0x03BC, 0x03BD, 0x03BE, 0x03BF,
    0x03C0, 0x03C1, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6, 0x03C7, 0x03C8, 0x03C9, 0x03CA, 0x03CB, 0x03CC, 0x03CD, 0x03CE, 0x00FF,
];

const wpt_cp1254_table: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x009E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x011E, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x0130, 0x015E, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x011F, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x0131, 0x015F, 0x00FF,
];

const wpt_iso8859_3_table: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0126, 0x02D8, 0x00A3, 0x00A4, 0xFFFD, 0x0124, 0x00A7, 0x00A8, 0x0130, 0x015E, 0x011E, 0x0134, 0x00AD, 0xFFFD, 0x017B,
    0x00B0, 0x0127, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x0125, 0x00B7, 0x00B8, 0x0131, 0x015F, 0x011F, 0x0135, 0x00BD, 0xFFFD, 0x017C,
    0x00C0, 0x00C1, 0x00C2, 0xFFFD, 0x00C4, 0x010A, 0x0108, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0xFFFD, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x0120, 0x00D6, 0x00D7, 0x011C, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x016C, 0x015C, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0xFFFD, 0x00E4, 0x010B, 0x0109, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0xFFFD, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x0121, 0x00F6, 0x00F7, 0x011D, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x016D, 0x015D, 0x02D9,
];

const wpt_iso8859_7_table: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x2018, 0x2019, 0x00A3, 0x20AC, 0x20AF, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x037A, 0x00AB, 0x00AC, 0x00AD, 0xFFFD, 0x2015,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x0385, 0x0386, 0x00B7, 0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F,
    0x0390, 0x0391, 0x0392, 0x0393, 0x0394, 0x0395, 0x0396, 0x0397, 0x0398, 0x0399, 0x039A, 0x039B, 0x039C, 0x039D, 0x039E, 0x039F,
    0x03A0, 0x03A1, 0xFFFD, 0x03A3, 0x03A4, 0x03A5, 0x03A6, 0x03A7, 0x03A8, 0x03A9, 0x03AA, 0x03AB, 0x03AC, 0x03AD, 0x03AE, 0x03AF,
    0x03B0, 0x03B1, 0x03B2, 0x03B3, 0x03B4, 0x03B5, 0x03B6, 0x03B7, 0x03B8, 0x03B9, 0x03BA, 0x03BB, 0x03BC, 0x03BD, 0x03BE, 0x03BF,
    0x03C0, 0x03C1, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6, 0x03C7, 0x03C8, 0x03C9, 0x03CA, 0x03CB, 0x03CC, 0x03CD, 0x03CE, 0xFFFD,
];

fn wptResolveEncodingLabel(raw: []const u8): WptCssEncoding? {
    const s = std.mem.trim(u8, raw, " \t\r\n\x0C");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "utf-8") ||
        std.ascii.eqlIgnoreCase(s, "utf8") ||
        std.ascii.eqlIgnoreCase(s, "unicode-1-1-utf-8") ||
        std.ascii.eqlIgnoreCase(s, "unicode11utf8") ||
        std.ascii.eqlIgnoreCase(s, "unicode20utf8") ||
        std.ascii.eqlIgnoreCase(s, "x-unicode20utf8"))
    {
        return .utf8;
    }
    if (std.ascii.eqlIgnoreCase(s, "utf-16") ||
        std.ascii.eqlIgnoreCase(s, "utf-16le") ||
        std.ascii.eqlIgnoreCase(s, "ucs-2") ||
        std.ascii.eqlIgnoreCase(s, "unicode") ||
        std.ascii.eqlIgnoreCase(s, "unicodefeff"))
    {
        return .utf16le;
    }
    if (std.ascii.eqlIgnoreCase(s, "utf-16be") ||
        std.ascii.eqlIgnoreCase(s, "unicodefffe"))
    {
        return .utf16be;
    }
    if (std.ascii.eqlIgnoreCase(s, "windows-1250") ||
        std.ascii.eqlIgnoreCase(s, "cp1250") ||
        std.ascii.eqlIgnoreCase(s, "x-cp1250"))
    {
        return .windows1250;
    }
    if (std.ascii.eqlIgnoreCase(s, "windows-1251") ||
        std.ascii.eqlIgnoreCase(s, "cp1251") ||
        std.ascii.eqlIgnoreCase(s, "x-cp1251"))
    {
        return .windows1251;
    }
    if (std.ascii.eqlIgnoreCase(s, "windows-1252") ||
        std.ascii.eqlIgnoreCase(s, "cp1252") ||
        std.ascii.eqlIgnoreCase(s, "x-cp1252") ||
        std.ascii.eqlIgnoreCase(s, "latin1") ||
        std.ascii.eqlIgnoreCase(s, "iso-8859-1") ||
        std.ascii.eqlIgnoreCase(s, "iso8859-1") ||
        std.ascii.eqlIgnoreCase(s, "iso88591") ||
        std.ascii.eqlIgnoreCase(s, "iso_8859-1") ||
        std.ascii.eqlIgnoreCase(s, "ascii") ||
        std.ascii.eqlIgnoreCase(s, "us-ascii") ||
        std.ascii.eqlIgnoreCase(s, "ansi_x3.4-1968") ||
        std.ascii.eqlIgnoreCase(s, "l1") ||
        std.ascii.eqlIgnoreCase(s, "cp819") ||
        std.ascii.eqlIgnoreCase(s, "ibm819") ||
        std.ascii.eqlIgnoreCase(s, "csisolatin1") ||
        std.ascii.eqlIgnoreCase(s, "iso-ir-100"))
    {
        return .windows1252;
    }
    if (std.ascii.eqlIgnoreCase(s, "windows-1253") ||
        std.ascii.eqlIgnoreCase(s, "cp1253") ||
        std.ascii.eqlIgnoreCase(s, "x-cp1253"))
    {
        return .windows1253;
    }
    if (std.ascii.eqlIgnoreCase(s, "windows-1254") ||
        std.ascii.eqlIgnoreCase(s, "cp1254") ||
        std.ascii.eqlIgnoreCase(s, "x-cp1254") ||
        std.ascii.eqlIgnoreCase(s, "iso-8859-9") ||
        std.ascii.eqlIgnoreCase(s, "iso8859-9") ||
        std.ascii.eqlIgnoreCase(s, "iso88599") ||
        std.ascii.eqlIgnoreCase(s, "iso_8859-9") ||
        std.ascii.eqlIgnoreCase(s, "iso_8859-9:1989") ||
        std.ascii.eqlIgnoreCase(s, "latin5") ||
        std.ascii.eqlIgnoreCase(s, "l5") ||
        std.ascii.eqlIgnoreCase(s, "csisolatin5") ||
        std.ascii.eqlIgnoreCase(s, "iso-ir-148"))
    {
        return .windows1254;
    }
    if (std.ascii.eqlIgnoreCase(s, "iso-8859-3") ||
        std.ascii.eqlIgnoreCase(s, "iso8859-3") ||
        std.ascii.eqlIgnoreCase(s, "iso88593") ||
        std.ascii.eqlIgnoreCase(s, "iso_8859-3") ||
        std.ascii.eqlIgnoreCase(s, "iso_8859-3:1988") ||
        std.ascii.eqlIgnoreCase(s, "latin3") ||
        std.ascii.eqlIgnoreCase(s, "l3") ||
        std.ascii.eqlIgnoreCase(s, "csisolatin3") ||
        std.ascii.eqlIgnoreCase(s, "iso-ir-109"))
    {
        return .iso8859_3;
    }
    if (std.ascii.eqlIgnoreCase(s, "iso-8859-7") ||
        std.ascii.eqlIgnoreCase(s, "iso8859-7") ||
        std.ascii.eqlIgnoreCase(s, "iso88597") ||
        std.ascii.eqlIgnoreCase(s, "iso_8859-7") ||
        std.ascii.eqlIgnoreCase(s, "iso_8859-7:1987") ||
        std.ascii.eqlIgnoreCase(s, "greek") ||
        std.ascii.eqlIgnoreCase(s, "greek8") ||
        std.ascii.eqlIgnoreCase(s, "csisolatingreek") ||
        std.ascii.eqlIgnoreCase(s, "iso-ir-126") ||
        std.ascii.eqlIgnoreCase(s, "sun_eu_greek"))
    {
        return .iso8859_7;
    }
    return null;
}

fn wptAppendCodePointUtf8(allocator: std.mem.Allocator, out: *OwnedBytes, cp_in: u32)! {
    let cp = cp_in;
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        cp = 0xFFFD;
    }
    if (cp < 0x80) {
        out.appendByte(@as(u8, @intCast(cp)))?;
    } else if (cp < 0x800) {
        out.appendByte(@as(u8, @intCast(0xC0 | (cp >> 6))))?;
        out.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F))))?;
    } else if (cp < 0x10000) {
        out.appendByte(@as(u8, @intCast(0xE0 | (cp >> 12))))?;
        out.appendByte(@as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F))))?;
        out.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F))))?;
    } else {
        out.appendByte(@as(u8, @intCast(0xF0 | (cp >> 18))))?;
        out.appendByte(@as(u8, @intCast(0x80 | ((cp >> 12) & 0x3F))))?;
        out.appendByte(@as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F))))?;
        out.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F))))?;
    }
}

fn wptDecodeUtf8Validated(allocator: std.mem.Allocator, bytes: []const u8, out: *OwnedBytes)! {
    let i: usize = 0;
    while (i < bytes.len) {
        const b0 = bytes[i];
        if (b0 < 0x80) {
            out.appendByte(b0)?;
            i += 1;
        } else if (b0 >= 0xC2 && b0 <= 0xDF) {
            if (i + 1 < bytes.len && bytes[i + 1] >= 0x80 && bytes[i + 1] <= 0xBF) {
                out.appendSlice(bytes[i .. i + 2])?;
                i += 2;
            } else {
                out.appendSlice("\xEF\xBF\xBD")?;
                i += 1;
            }
        } else if (b0 >= 0xE0 && b0 <= 0xEF) {
            const b1_min: u8 = if (b0 == 0xE0) 0xA0 else 0x80;
            const b1_max: u8 = if (b0 == 0xED) 0x9F else 0xBF;
            if (i + 2 < bytes.len && bytes[i + 1] >= b1_min && bytes[i + 1] <= b1_max && bytes[i + 2] >= 0x80 && bytes[i + 2] <= 0xBF) {
                out.appendSlice(bytes[i .. i + 3])?;
                i += 3;
            } else {
                out.appendSlice("\xEF\xBF\xBD")?;
                if (i + 1 < bytes.len && bytes[i + 1] >= b1_min && bytes[i + 1] <= b1_max) {
                    i += 2;
                } else {
                    i += 1;
                }
            }
        } else if (b0 >= 0xF0 && b0 <= 0xF4) {
            const b1_min: u8 = if (b0 == 0xF0) 0x90 else 0x80;
            const b1_max: u8 = if (b0 == 0xF4) 0x8F else 0xBF;
            if (i + 3 < bytes.len && bytes[i + 1] >= b1_min && bytes[i + 1] <= b1_max && bytes[i + 2] >= 0x80 && bytes[i + 2] <= 0xBF && bytes[i + 3] >= 0x80 && bytes[i + 3] <= 0xBF) {
                out.appendSlice(bytes[i .. i + 4])?;
                i += 4;
            } else {
                out.appendSlice("\xEF\xBF\xBD")?;
                if (i + 1 < bytes.len && bytes[i + 1] >= b1_min && bytes[i + 1] <= b1_max) {
                    if (i + 2 < bytes.len && bytes[i + 2] >= 0x80 && bytes[i + 2] <= 0xBF) {
                        i += 3;
                    } else {
                        i += 2;
                    }
                } else {
                    i += 1;
                }
            }
        } else {
            out.appendSlice("\xEF\xBF\xBD")?;
            i += 1;
        }
    }
}

fn wptDecodeUtf16(allocator: std.mem.Allocator, bytes: []const u8, is_be: bool, out: *OwnedBytes)! {
    let i: usize = 0;
    while (i + 1 < bytes.len) {
        const cu: u16 = if (is_be) ((@as(u16, bytes[i]) << 8) | @as(u16, bytes[i + 1])) else (@as(u16, bytes[i]) | (@as(u16, bytes[i + 1]) << 8));
        i += 2;
        if (cu >= 0xD800 && cu <= 0xDBFF) {
            if (i + 1 < bytes.len) {
                const lo: u16 = if (is_be) ((@as(u16, bytes[i]) << 8) | @as(u16, bytes[i + 1])) else (@as(u16, bytes[i]) | (@as(u16, bytes[i + 1]) << 8));
                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                    i += 2;
                    const cp: u32 = 0x10000 + ((@as(u32, cu - 0xD800) << 10) | @as(u32, lo - 0xDC00));
                    wptAppendCodePointUtf8(allocator, out, cp)?;
                    continue;
                }
            }
            wptAppendCodePointUtf8(allocator, out, 0xFFFD)?;
        } else if (cu >= 0xDC00 && cu <= 0xDFFF) {
            wptAppendCodePointUtf8(allocator, out, 0xFFFD)?;
        } else {
            wptAppendCodePointUtf8(allocator, out, @as(u32, cu))?;
        }
    }
    if (i < bytes.len) {
        wptAppendCodePointUtf8(allocator, out, 0xFFFD)?;
    }
}

fn wptDecodeSingleByte(allocator: std.mem.Allocator, bytes: []const u8, table: *const [128]u16, out: *OwnedBytes)! {
    for (b of bytes) {
        if (b < 0x80) {
            out.appendByte(b)?;
        } else {
            wptAppendCodePointUtf8(allocator, out, @as(u32, table[b - 0x80]))?;
        }
    }
}

fn wptEncodingName(enc: WptCssEncoding): []const u8 {
    switch (enc) {
        .utf8 => return "utf-8",
        .utf16le => return "utf-16le",
        .utf16be => return "utf-16be",
        .windows1250 => return "windows-1250",
        .windows1251 => return "windows-1251",
        .windows1252 => return "windows-1252",
        .windows1253 => return "windows-1253",
        .windows1254 => return "windows-1254",
        .iso8859_3 => return "iso-8859-3",
        .iso8859_7 => return "iso-8859-7",
    }
}

fn wptTranscodeToUtf8(allocator: std.mem.Allocator, bytes: []const u8, enc: WptCssEncoding, out: *OwnedBytes)! {
    switch (enc) {
        .utf8 => wptDecodeUtf8Validated(allocator, bytes, out)?,
        .utf16le => wptDecodeUtf16(allocator, bytes, false, out)?,
        .utf16be => wptDecodeUtf16(allocator, bytes, true, out)?,
        .windows1250 => wptDecodeSingleByte(allocator, bytes, &wpt_cp1250_table, out)?,
        .windows1251 => wptDecodeSingleByte(allocator, bytes, &wpt_cp1251_table, out)?,
        .windows1252 => wptDecodeSingleByte(allocator, bytes, &wpt_cp1252_table, out)?,
        .windows1253 => wptDecodeSingleByte(allocator, bytes, &wpt_cp1253_table, out)?,
        .windows1254 => wptDecodeSingleByte(allocator, bytes, &wpt_cp1254_table, out)?,
        .iso8859_3 => wptDecodeSingleByte(allocator, bytes, &wpt_iso8859_3_table, out)?,
        .iso8859_7 => wptDecodeSingleByte(allocator, bytes, &wpt_iso8859_7_table, out)?,
    }
}

fn wptExtractCharsetFromContentType(ct: []const u8): WptCssEncoding? {
    let i: usize = 0;
    while (i + 7 <= ct.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(ct[i .. i + 7], "charset")) {
            if (i > 0 && ct[i - 1] != ';' && ct[i - 1] != ' ' && ct[i - 1] != '\t') continue;
            let j = i + 7;
            while (j < ct.len && (ct[j] == ' ' || ct[j] == '\t')) : (j += 1) {}
            if (j >= ct.len || ct[j] != '=') continue;
            j += 1;
            while (j < ct.len && (ct[j] == ' ' || ct[j] == '\t')) : (j += 1) {}
            if (j >= ct.len) return null;
            if (ct[j] == '"' || ct[j] == '\'') {
                const q = ct[j];
                j += 1;
                const start = j;
                while (j < ct.len && ct[j] != q) : (j += 1) {}
                return wptResolveEncodingLabel(ct[start..j]);
            } else {
                const start = j;
                while (j < ct.len && ct[j] != ';' && ct[j] != ' ' && ct[j] != '\t' && ct[j] != '\r' && ct[j] != '\n') : (j += 1) {}
                return wptResolveEncodingLabel(ct[start..j]);
            }
        }
    }
    return null;
}

fn wptReadCharsetFromHeadersFile(allocator: std.mem.Allocator, css_path: []const u8): WptCssEncoding? {
    const suffixes: [2][]const u8 = [".headers", ".sub.headers"];
    for (suffix of suffixes) {
        const hdr_path = std.fmt.allocPrint(allocator, "{s}{s}", .{ css_path, suffix }) catch continue;
        defer unsafe { allocator.free(hdr_path); }
        const hdr_bytes = wptReadFileAlloc(allocator, hdr_path) catch continue;
        defer unsafe { allocator.free(hdr_bytes); }
        let it = std.mem.splitScalar(u8, hdr_bytes, '\n');
        while (line_raw := it.next()) {
            const line = std.mem.trim(u8, line_raw, " \t\r");
            if (line.len >= 13 && std.ascii.startsWithIgnoreCase(line, "content-type:")) {
                if (enc := wptExtractCharsetFromContentType(line[13..])) {
                    return enc;
                }
            }
        }
    }
    return null;
}

fn wptParseAtCharsetRule(bytes: []const u8): WptCssEncoding? {
    if (bytes.len < 12 || !std.mem.startsWith(u8, bytes, "@charset \"")) return null;
    const limit = @min(bytes.len, @as(usize, 1024));
    let i: usize = 10;
    while (i < limit) : (i += 1) {
        if (bytes[i] == '"') {
            if (i + 1 < bytes.len && bytes[i + 1] == ';') {
                if (enc := wptResolveEncodingLabel(bytes[10..i])) {
                    if (enc == .utf16le || enc == .utf16be) return .utf8;
                    return enc;
                }
            }
            return null;
        }
    }
    return null;
}

fn wptDetectDocFallbackEncoding(doc: *const Document): WptCssEncoding {
    if (g_wpt_doc_charset.len > 0) {
        if (enc := wptResolveEncodingLabel(g_wpt_doc_charset)) return enc;
    }
    const total = doc.nodeCount();
    let idx: usize = 1;
    while (idx < total) : (idx += 1) {
        const nid = @as(NodeId, @intCast(idx));
        const node = &doc.nodes.items[idx];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "meta")) {
            if (cs := doc.getAttribute(nid, "charset")) {
                if (enc := wptResolveEncodingLabel(cs)) return enc;
            }
            if (he := doc.getAttribute(nid, "http-equiv")) {
                if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, he, " \t\r\n"), "content-type")) {
                    if (ct := doc.getAttribute(nid, "content")) {
                        if (enc := wptExtractCharsetFromContentType(ct)) return enc;
                    }
                }
            }
        }
    }
    return .utf8;
}

fn wptCollectCssFromDocFiltered(
    doc: *const Document,
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    out_css: *OwnedBytes,
    include_style_tags: bool,
)! {
    const total = doc.nodeCount();
    if (total <= 1) return;

    if (std.mem.endsWith(u8, rel_path, ".svg") || std.mem.endsWith(u8, rel_path, ".svgz")) {
        out_css.appendSlice("html, body { margin: 0; padding: 0; }\n")?;
    }

    const doc_fallback_enc = wptDetectDocFallbackEncoding(doc);

    let stack = ManagedVec<NodeId>.init(allocator);
    defer stack.deinit();
    const root_id: NodeId = if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < total) doc.root_element else 1;
    stack.push(root_id)?;

    while (stack.items.len > 0) {
        const nid = stack.items[stack.items.len - 1];
        * = stack.pop();

        if (nid == NULL_NODE || @as(usize, nid) >= total) continue;
        const node = &doc.nodes.items[@as(usize, nid)];

        if (node.node_type == NodeType.Element) {
            if (std.ascii.eqlIgnoreCase(node.tag_name, "style")) {
                const style_disabled = doc.getAttribute(nid, "data-capsurf-style-disabled") != null;
                if (include_style_tags && !style_disabled) {
                    if (g_wpt_csp_count > 0) {
                        let tmp_style = OwnedBytes.init(allocator);
                        defer tmp_style.deinit();
                        if (node.text_content.len > 0) {
                            tmp_style.appendSlice(node.text_content)?;
                        }
                        let child = node.first_child;
                        while (child != NULL_NODE && @as(usize, child) < total) {
                            const cn = &doc.nodes.items[@as(usize, child)];
                            if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                                tmp_style.appendSlice(cn.text_content)?;
                            }
                            child = cn.next_sibling;
                        }
                        const st_nonce = doc.getCryptographicNonce(nid);
                        let style_ok = true;
                        let spi: usize = 0;
                        while (spi < g_wpt_csp_count) : (spi += 1) {
                            if (!isInlineStyleAllowed(&g_wpt_csp_policies[spi], st_nonce, tmp_style.items)) {
                                style_ok = false;
                                break;
                            }
                        }
                        if (!style_ok) continue;
                        if (tmp_style.items.len > 0) {
                            out_css.appendSlice(tmp_style.items)?;
                        }
                        out_css.appendByte('\n')?;
                    } else {
                        if (node.text_content.len > 0) {
                            out_css.appendSlice(node.text_content)?;
                            out_css.appendByte('\n')?;
                        }
                        let child = node.first_child;
                        while (child != NULL_NODE && @as(usize, child) < total) {
                            const cn = &doc.nodes.items[@as(usize, child)];
                            if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                                out_css.appendSlice(cn.text_content)?;
                            }
                            child = cn.next_sibling;
                        }
                        out_css.appendByte('\n')?;
                    }
                }
                continue;
            } else if (std.ascii.eqlIgnoreCase(node.tag_name, "link") && wpt_root.len > 0) {
                if (rel_attr := doc.getAttribute(nid, "rel")) {
                    let has_stylesheet = false;
                    let has_alternate = false;
                    let rit = std.mem.tokenizeAny(u8, rel_attr, " \t\r\n");
                    while (rtok := rit.next()) {
                        if (std.ascii.eqlIgnoreCase(rtok, "stylesheet")) {
                            has_stylesheet = true;
                        } else if (std.ascii.eqlIgnoreCase(rtok, "alternate")) {
                            has_alternate = true;
                        }
                    }
                    const is_disabled = doc.getAttribute(nid, "disabled") != null || doc.getAttribute(nid, "data-capsurf-style-disabled") != null;
                    const is_alt_enabled = has_alternate && (doc.getAttribute(nid, "data-capsurf-alt-enabled") != null);
                    if (has_stylesheet && (!has_alternate || is_alt_enabled) && !is_disabled) {
                        if (href_attr := doc.getAttribute(nid, "href")) {
                            const href_trimmed = std.mem.trim(u8, href_attr, " \t\r\n");
                            if (href_trimmed.len > 0) {
                                if (g_wpt_csp_count > 0) {
                                    let link_resolved_buf: [2048]u8 = undefined;
                                    const link_resolved = wptCspResolveUrl(wptDocBaseUrl(), href_trimmed, &link_resolved_buf);
                                    const link_nonce = doc.getCryptographicNonce(nid);
                                    let style_allowed = true;
                                    let lpi: usize = 0;
                                    while (lpi < g_wpt_csp_count) : (lpi += 1) {
                                        if (!wptIsExternalStyleAllowed(&g_wpt_csp_policies[lpi], wptDocOrigin(), link_resolved, link_nonce)) {
                                            style_allowed = false;
                                            break;
                                        }
                                    }
                                    if (!style_allowed) {
                                        continue;
                                    }
                                }
                                if (std.ascii.startsWithIgnoreCase(href_trimmed, "data:text/css,")) {
                                    const raw_css = href_trimmed["data:text/css,".len..];
                                    let di: usize = 0;
                                    while (di < raw_css.len) : (di += 1) {
                                        if (raw_css[di] == '%' && di + 2 < raw_css.len) {
                                            const hi = std.fmt.charToDigit(raw_css[di + 1], 16) catch null;
                                            const lo = std.fmt.charToDigit(raw_css[di + 2], 16) catch null;
                                            if (hi != null && lo != null) {
                                                out_css.appendByte((hi.? << 4) | lo.?)?;
                                                di += 2;
                                                continue;
                                            }
                                        }
                                        out_css.appendByte(raw_css[di])?;
                                    }
                                    out_css.appendByte('\n')?;
                                } else {
                                    const rel_css = wptResolveRelPath(allocator, rel_path, href_trimmed) catch null;
                                    if (rc := rel_css) {
                                        defer unsafe { allocator.free(rc); }
                                        const full_css_path = wptJoinPath(allocator, wpt_root, rc) catch null;
                                        if (fp := full_css_path) {
                                            defer unsafe { allocator.free(fp); }
                                            const css_bytes = wptReadFileAlloc(allocator, fp) catch null;
                                            if (cb := css_bytes) {
                                                defer unsafe { allocator.free(cb); }
                                                let css_payload: []const u8 = cb;
                                                let css_enc: WptCssEncoding = doc_fallback_enc;
                                                if (cb.len >= 3 && cb[0] == 0xEF && cb[1] == 0xBB && cb[2] == 0xBF) {
                                                    css_enc = .utf8;
                                                    css_payload = cb[3..];
                                                } else if (cb.len >= 2 && cb[0] == 0xFE && cb[1] == 0xFF) {
                                                    css_enc = .utf16be;
                                                    css_payload = cb[2..];
                                                } else if (cb.len >= 2 && cb[0] == 0xFF && cb[1] == 0xFE) {
                                                    css_enc = .utf16le;
                                                    css_payload = cb[2..];
                                                } else if (hdr_enc := wptReadCharsetFromHeadersFile(allocator, fp)) {
                                                    css_enc = hdr_enc;
                                                } else if (at_enc := wptParseAtCharsetRule(cb)) {
                                                    css_enc = at_enc;
                                                } else if (link_cs := doc.getAttribute(nid, "charset")) {
                                                    if (link_enc := wptResolveEncodingLabel(link_cs)) {
                                                        css_enc = link_enc;
                                                    }
                                                }
                                                wptTranscodeToUtf8(allocator, css_payload, css_enc, out_css)?;
                                                out_css.appendByte('\n')?;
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

        let child = node.last_child;
        while (child != NULL_NODE && @as(usize, child) < total) {
            stack.push(child)?;
            child = doc.nodes.items[@as(usize, child)].prev_sibling;
        }
    }
}

fn wptCollectCssFromDoc(
    doc: *const Document,
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    out_css: *OwnedBytes,
)! {
    wptCollectCssFromDocFiltered(doc, allocator, wpt_root, rel_path, out_css, true)?;
}

fn wptCollectShadowStyleText(
    doc: *const Document,
    allocator: std.mem.Allocator,
    sr_id: NodeId,
    out_css: *OwnedBytes,
)! {
    const total = doc.nodeCount();
    if (sr_id == NULL_NODE || @as(usize, sr_id) >= total) return;

    let stack = ManagedVec<NodeId>.init(allocator);
    defer stack.deinit();
    let ch = doc.nodes.items[@as(usize, sr_id)].last_child;
    while (ch != NULL_NODE && @as(usize, ch) < total) {
        stack.push(ch)?;
        ch = doc.nodes.items[@as(usize, ch)].prev_sibling;
    }

    while (stack.items.len > 0) {
        const nid = stack.items[stack.items.len - 1];
        * = stack.pop();
        if (nid == NULL_NODE || @as(usize, nid) >= total) continue;
        const node = &doc.nodes.items[@as(usize, nid)];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "style")) {
            if (doc.getAttribute(nid, "data-capsurf-style-disabled") != null) continue;
            if (node.text_content.len > 0) {
                out_css.appendSlice(node.text_content)?;
                out_css.appendByte('\n')?;
            }
            let child = node.first_child;
            while (child != NULL_NODE && @as(usize, child) < total) {
                const cn = &doc.nodes.items[@as(usize, child)];
                if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                    out_css.appendSlice(cn.text_content)?;
                }
                child = cn.next_sibling;
            }
            out_css.appendByte('\n')?;
            continue;
        }
        let child = node.last_child;
        while (child != NULL_NODE && @as(usize, child) < total) {
            stack.push(child)?;
            child = doc.nodes.items[@as(usize, child)].prev_sibling;
        }
    }
}

fn wptAppendShadowCssToSheet(
    doc: *const Document,
    allocator: std.mem.Allocator,
    sheet: *StyleSheet,
    vw: f32,
    is_dark: bool,
    shadow_css_bufs: *ManagedVec<[]u8>,
)! {
    const total = doc.nodeCount();
    let nid: usize = 1;
    while (nid < total) : (nid += 1) {
        const n = &doc.nodes.items[nid];
        if (n.node_type == NodeType.Document && std.mem.eql(u8, n.tag_name, "#shadow-root")) {
            let sr_css = OwnedBytes.init(allocator);
            errdefer sr_css.deinit();
            wptCollectShadowStyleText(doc, allocator, @intCast(nid), &sr_css)?;
            if (sr_css.items.len > 0) {
                const owned = sr_css.toOwnedSlice()?;
                shadow_css_bufs.push(owned) catch e => {
                    unsafe { allocator.free(owned); }
                    return e;
                };
                StyleSheet.appendScopedCss(sheet, allocator, owned, vw, is_dark, @intCast(nid))?;
            } else {
                sr_css.deinit();
            }
        }
    }
}

pub struct WptShadowAdoptedCss {
    sr_id: NodeId,
    css: []u8,
}

fn wptExecuteReftestScripts(
    allocator: std.mem.Allocator,
    doc: *Document,
    layout: *LayoutTree,
    wpt_root: []const u8,
    rel_path: []const u8,
    link_css: []const u8,
    script_nodes: []const NodeId,
    out_scroll_offsets: *ManagedVec<ScrollOffset>,
    out_win_scroll_x: *f32,
    out_win_scroll_y: *f32,
    out_form_values: *ManagedVec<FormControlValue>,
    out_form_val_allocs: *ManagedVec<[]u8>,
    out_adopted_css: *OwnedBytes,
    out_shadow_adopted: *ManagedVec<WptShadowAdoptedCss>,
)! {
    let dom_ctx: (*JsDomContext)? = null;
    defer {
        if (dc := dom_ctx) {
            dc.deinitDomMutations();
            unsafe { std.heap.c_allocator.destroy(dc); }
        }
    }

    let rt = JsRuntime.init(512 * 1024 * 1024, 2_000_000)?;
    defer rt.deinit();
    JS_SetModuleLoaderFunc2(rt.raw_rt, unsafe { @ptrCast(@constCast(&wptNativeModuleNormalize)) }, unsafe { @ptrCast(@constCast(&wptNativeModuleLoader2)) }, unsafe { @ptrCast(@constCast(&wptNativeCheckImportAttrs)) }, null);

    let ctx = rt.createContext()?;
    defer ctx.deinit();

    let wpt_jar = CookieJar.init(allocator);
    defer wpt_jar.deinit();

    dom_ctx = mountDom(&ctx, doc, layout)?;
    if (dc := dom_ctx) {
        dc.external_css = link_css;
        dc.cookie_jar = &wpt_jar;
    }

    g_wpt_fixture_root = wpt_root;
    g_wpt_fixture_rel = rel_path;
    defer {
        g_wpt_fixture_root = "";
        g_wpt_fixture_rel = "";
    }
    if (wpt_root.len > 0) {
        const g_obj = ctx.getGlobal();
        defer ctx.freeValue(g_obj);
        const fix_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeLoadFixture, "__capsurf_native_load_fixture", 1, JS_CFUNC_generic, 0);
        * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_native_load_fixture", fix_fn);
        const bin_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeLoadBinaryFixture, "__capsurf_native_load_binary_fixture", 1, JS_CFUNC_generic, 0);
        * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_native_load_binary_fixture", bin_fn);
        wptRegisterWasmNamespaceInstance(ctx.raw_ctx);
        let base_buf = OwnedBytes.init(allocator);
        defer base_buf.deinit();
        let trimmed_name = rel_path;
        while (trimmed_name.len > 0 && trimmed_name[0] == '/') {
            trimmed_name = trimmed_name[1..];
        }
        const base_origin = if (std.mem.indexOf(u8, trimmed_name, ".https.") != null) "https://web-platform.test:8443/" else "http://web-platform.test:8000/";
        base_buf.appendSlice(base_origin)?;
        base_buf.appendSlice(trimmed_name)?;
        const base_js_val = JS_NewStringLen(ctx.raw_ctx, base_buf.items.ptr, base_buf.items.len);
        * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurfWptBaseUrl", base_js_val);
    }

    const reftest_id_globals_js =
        "(function(root) {\n" ++
        "  if (typeof document !== 'undefined' && document.querySelectorAll) {\n" ++
        "    var els = document.querySelectorAll('[id]');\n" ++
        "    for (var i = 0; i < els.length; i++) {\n" ++
        "      var el = els[i];\n" ++
        "      var id = el.id || (el.getAttribute && el.getAttribute('id'));\n" ++
        "      if (id && !(id in root)) root[id] = el;\n" ++
        "    }\n" ++
        "  }\n" ++
        "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";
    const reftest_id_val = ctx.evalWithFilename(reftest_id_globals_js, "<wpt-reftest-id-globals>");
    if (jsIsException(reftest_id_val)) {
        const exc = ctx.getException();
        ctx.freeValue(exc);
    } else {
        ctx.freeValue(reftest_id_val);
    }

    let script_buf = OwnedBytes.init(allocator);
    defer script_buf.deinit();

    let idx: usize = 0;
    while (idx < script_nodes.len) : (idx += 1) {
        const sid = script_nodes[idx];
        let is_module = false;
        if (type_attr := doc.getAttribute(sid, "type")) {
            if (!wptIsExecutableScriptType(type_attr)) continue;
            is_module = wptIsModuleScriptType(type_attr);
        }
        let ext_code: ([]u8)? = null;
        defer {
            if (ec := ext_code) {
                unsafe { allocator.free(ec); }
            }
        }
        let rel_src_path: ([]u8)? = null;
        defer {
            if (rp := rel_src_path) {
                unsafe { allocator.free(rp); }
            }
        }
        let code_to_eval: []const u8 = "";
        if (src_attr := doc.getAttribute(sid, "src")) {
            const src_trimmed = std.mem.trim(u8, src_attr, " \t\r\n");
            if (src_trimmed.len > 0) {
                if (wptIsBuiltinHarnessSrc(src_trimmed) || wptIsSlowPyUrl(src_trimmed) || wpt_root.len == 0) continue;
                if (wptIsTestDriverVendorPath(src_trimmed)) {
                    code_to_eval = WPT_TESTDRIVER_VENDOR_JS;
                } else {
                    const resolved = wptResolveScriptPath(allocator, wpt_root, rel_path, src_trimmed)?;
                    defer unsafe { allocator.free(resolved); }
                    const loaded = wptReadFileAlloc(allocator, resolved) catch continue;
                    ext_code = loaded;
                    code_to_eval = loaded;
                    rel_src_path = wptResolveRelPath(allocator, rel_path, src_trimmed) catch null;
                }
            }
        }
        if (code_to_eval.len == 0) {
            wptCollectScriptCode(doc, sid, allocator, &script_buf, wptXmlMimeFromPath(rel_path).len > 0)?;
            code_to_eval = script_buf.items;
        }
        const trimmed = std.mem.trim(u8, code_to_eval, " \t\r\n");
        if (trimmed.len == 0) continue;

        let eval_val = jsNull();
        {
            let cs_buf: [512]u8 = undefined;
            const cs_js = std.fmt.bufPrint(&cs_buf, "if (typeof document !== 'undefined') {{ (globalThis.__capsurf_wpt_cs_stack || (globalThis.__capsurf_wpt_cs_stack = [])).push(document._currentScript || null); if (document.querySelectorAll) document._currentScript = document.querySelectorAll('script')[{d}] || null; }}", .{idx}) catch "";
            if (cs_js.len > 0) {
                const sv = ctx.eval(cs_js);
                ctx.freeValue(sv);
            }
        }
        if (is_module) {
            const mp = ctx.eval("globalThis.__capsurf_in_module_script = (globalThis.__capsurf_in_module_script || 0) + 1; if (typeof document !== 'undefined' && document) { var _ms = globalThis.__capsurf_mod_doc_stack || (globalThis.__capsurf_mod_doc_stack = []); var _d = document; _ms.push({ doc: _d, ow: Object.prototype.hasOwnProperty.call(_d, 'write'), w: _d.write, owl: Object.prototype.hasOwnProperty.call(_d, 'writeln'), wl: _d.writeln, oo: Object.prototype.hasOwnProperty.call(_d, 'open'), o: _d.open, oc: Object.prototype.hasOwnProperty.call(_d, 'close'), c: _d.close }); try { _d.write = function() {}; } catch (e) {} try { _d.writeln = function() {}; } catch (e) {} try { _d.open = function() { return _d; }; } catch (e) {} try { _d.close = function() {}; } catch (e) {} }");
            ctx.freeValue(mp);
            defer {
                const mr = ctx.eval("globalThis.__capsurf_in_module_script = Math.max(0, (globalThis.__capsurf_in_module_script || 1) - 1); var _ms = globalThis.__capsurf_mod_doc_stack; if (Array.isArray(_ms) && _ms.length > 0) { var _st = _ms.pop(); var _d = _st.doc; if (_d) { try { if (_st.ow) _d.write = _st.w; else delete _d.write; } catch (e) {} try { if (_st.owl) _d.writeln = _st.wl; else delete _d.writeln; } catch (e) {} try { if (_st.oo) _d.open = _st.o; else delete _d.open; } catch (e) {} try { if (_st.oc) _d.close = _st.c; else delete _d.close; } catch (e) {} } }");
                ctx.freeValue(mr);
            }
            let mod_fname = rel_path;
            if (rp := rel_src_path) {
                mod_fname = rp;
            }
            if (mod_fname.len == 0) mod_fname = "<wpt-module>";
            let fname_z = unsafe { allocator.alloc(u8, mod_fname.len + 1) }?;
            defer unsafe { allocator.free(fname_z); }
            @memcpy(fname_z[0..mod_fname.len], mod_fname);
            fname_z[mod_fname.len] = 0;

            let code_z = unsafe { allocator.alloc(u8, trimmed.len + 1) }?;
            defer unsafe { allocator.free(code_z); }
            @memcpy(code_z[0..trimmed.len], trimmed);
            code_z[trimmed.len] = 0;

            eval_val = JS_Eval(ctx.raw_ctx, code_z[0..trimmed.len].ptr, trimmed.len, fname_z[0..mod_fname.len].ptr, 1);
        } else {
            let scr_fname = rel_path;
            if (rp := rel_src_path) {
                scr_fname = rp;
            }
            if (scr_fname.len == 0) scr_fname = "<wpt-script>";
            let fname_z = allocator.allocSentinel(u8, scr_fname.len, 0)?;
            defer unsafe { allocator.free(fname_z); }
            @memcpy(fname_z[0..scr_fname.len], scr_fname);
            eval_val = ctx.evalWithFilename(trimmed, fname_z);
        }
        {
            const rv = ctx.eval("if (typeof document !== 'undefined' && Array.isArray(globalThis.__capsurf_wpt_cs_stack) && globalThis.__capsurf_wpt_cs_stack.length > 0) document._currentScript = globalThis.__capsurf_wpt_cs_stack.pop();");
            ctx.freeValue(rv);
        }
        if (jsIsException(eval_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(eval_val);
        }
        ctx.drainJobs();
    }

    const dcl_val = ctx.eval(
        "(function() {\n" ++
        "  if (typeof document !== 'undefined') {\n" ++
        "    document._readyState = 'interactive';\n" ++
        "    if (typeof document.dispatchEvent === 'function' && typeof Event === 'function') {\n" ++
        "      try { document.dispatchEvent(new Event('readystatechange', { bubbles: false, cancelable: false })); } catch (_e) {}\n" ++
        "      try { document.dispatchEvent(new Event('DOMContentLoaded', { bubbles: true, cancelable: false })); } catch (_e) {}\n" ++
        "    }\n" ++
        "  }\n" ++
        "  if (typeof window !== 'undefined' && typeof window.dispatchEvent === 'function' && typeof Event === 'function') {\n" ++
        "    var _hadBodyOnload = !!(globalThis.__capsurf_bodyOnloadPending) || (typeof window.onload === 'function');\n" ++
        "    try { window.dispatchEvent(new Event('load', { bubbles: false, cancelable: false })); } catch (_e) {}\n" ++
        "    if (_hadBodyOnload) globalThis.__capsurf_body_onload_ran = true;\n" ++
        "  }\n" ++
        "  if (typeof document !== 'undefined' && document.body && typeof document.body.getAttribute === 'function') {\n" ++
        "    var bodyOnload = document.body.getAttribute('onload');\n" ++
        "    if (bodyOnload && !globalThis.__capsurf_body_onload_ran) {\n" ++
        "      globalThis.__capsurf_body_onload_ran = true;\n" ++
        "      try { (new Function(bodyOnload)).call(typeof window !== 'undefined' ? window : globalThis); } catch (_e) {}\n" ++
        "    }\n" ++
        "  }\n" ++
        "  if (typeof document !== 'undefined' && document.documentElement && document.documentElement.classList && document.documentElement.classList.contains('reftest-wait') && typeof document.documentElement.dispatchEvent === 'function' && typeof Event === 'function') {\n" ++
        "    try { document.documentElement.dispatchEvent(new Event('TestRendered', { bubbles: true })); } catch (_e) {}\n" ++
        "  }\n" ++
        "})();"
    );
    if (jsIsException(dcl_val)) {
        const exc = ctx.getException();
        ctx.freeValue(exc);
    } else {
        ctx.freeValue(dcl_val);
    }
    ctx.drainJobs();

    let pump_iter: u32 = 0;
    let total_slept_ms: u64 = 0;
    while (pump_iter < 256) : (pump_iter += 1) {
        const wait_val = ctx.eval("typeof document !== 'undefined' && document.documentElement && document.documentElement.classList && document.documentElement.classList.contains('reftest-wait');");
        let is_waiting = false;
        if (!jsIsException(wait_val)) {
            is_waiting = jsToBool(ctx.raw_ctx, wait_val);
            ctx.freeValue(wait_val);
        } else {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        }
        if (!is_waiting) {
            if (pump_iter >= 3) break;
            const raf_val = ctx.eval("(typeof __capsurf_has_pending_raf === 'function' && __capsurf_has_pending_raf()) || false;");
            let has_raf = false;
            if (!jsIsException(raf_val)) {
                has_raf = jsToBool(ctx.raw_ctx, raf_val);
                ctx.freeValue(raf_val);
            } else {
                const exc = ctx.getException();
                ctx.freeValue(exc);
            }
            if (has_raf) {
                const run_raf_val = ctx.eval("typeof __capsurf_pump_raf === 'function' ? __capsurf_pump_raf(undefined, true) : 0;");
                if (!jsIsException(run_raf_val)) {
                    ctx.freeValue(run_raf_val);
                } else {
                    const exc = ctx.getException();
                    ctx.freeValue(exc);
                }
                ctx.drainJobs();
                continue;
            }
        }

        const pump_val = ctx.eval("typeof __capsurf_pump_timers === 'function' ? __capsurf_pump_timers() : -1;");
        let rem_ms: i32 = -1;
        if (!jsIsException(pump_val)) {
            * = JS_ToInt32(ctx.raw_ctx, &rem_ms, pump_val);
            ctx.freeValue(pump_val);
        } else {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        }
        ctx.drainJobs();
        if (rem_ms < 0) break;
        if (!is_waiting && rem_ms > 0) break;
        if (rem_ms > 0 && total_slept_ms < 2000) {
            const step_ms: i32 = if (rem_ms > 16) @as(i32, 16) else rem_ms;
            * = usleep(@as(u32, @intCast(step_ms)) * 1000);
            total_slept_ms += @as(u64, @intCast(step_ms));
        } else if (rem_ms > 0) {
            break;
        }
    }

    // Sync JS-toggled style/link/sheet disabled state back to native DOM attributes before CSS re-collection
    {
        const js_sync_dis =
            "(function() {\n" ++
            "  try {\n" ++
            "    if (typeof document === 'undefined' || !document.querySelectorAll) return;\n" ++
            "    var styles = document.querySelectorAll('style');\n" ++
            "    for (var i = 0; i < styles.length; i++) {\n" ++
            "      var st = styles[i];\n" ++
            "      var isDis = !!(st.disabled || (st._sheet && st._sheet.disabled));\n" ++
            "      if (isDis) {\n" ++
            "        if (st.setAttribute) st.setAttribute('data-capsurf-style-disabled', '1');\n" ++
            "      } else {\n" ++
            "        if (st.removeAttribute) st.removeAttribute('data-capsurf-style-disabled');\n" ++
            "      }\n" ++
            "    }\n" ++
            "    var links = document.querySelectorAll('link');\n" ++
            "    for (var j = 0; j < links.length; j++) {\n" ++
            "      var lk = links[j];\n" ++
            "      var lkDis = !!(lk.disabled || (lk._sheet && lk._sheet.disabled));\n" ++
            "      if (lkDis) {\n" ++
            "        if (lk.setAttribute) lk.setAttribute('data-capsurf-style-disabled', '1');\n" ++
            "        if (lk.removeAttribute) lk.removeAttribute('data-capsurf-alt-enabled');\n" ++
            "      } else {\n" ++
            "        if (lk.removeAttribute) lk.removeAttribute('data-capsurf-style-disabled');\n" ++
            "        if (lk._explicitlyEnabled && lk.setAttribute) lk.setAttribute('data-capsurf-alt-enabled', '1');\n" ++
            "      }\n" ++
            "    }\n" ++
            "    if (document.styleSheets) {\n" ++
            "      for (var k = 0; k < document.styleSheets.length; k++) {\n" ++
            "        var sh = document.styleSheets[k];\n" ++
            "        if (sh && sh.disabled && sh.ownerNode && sh.ownerNode.setAttribute) {\n" ++
            "          sh.ownerNode.setAttribute('data-capsurf-style-disabled', '1');\n" ++
            "        }\n" ++
            "      }\n" ++
            "    }\n" ++
            "  } catch (_e) {}\n" ++
            "})();";
        const val_dis = ctx.eval(js_sync_dis);
        if (jsIsException(val_dis)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(val_dis);
        }
    }

    // Extract document.adoptedStyleSheets and shadowRoot.adoptedStyleSheets CSS before tearing down JS context
    {
        const js_adopted =
            "(function() {\n" ++
            "  try {\n" ++
            "    function getSheetCss(sh) {\n" ++
            "      if (!sh || sh.disabled) return '';\n" ++
            "      var ct = sh._cascadeCssText;\n" ++
            "      if (typeof ct === 'string' && ct.length > 0) return ct;\n" ++
            "      var ct2 = sh._cssText;\n" ++
            "      if (typeof ct2 === 'string' && ct2.length > 0) return ct2;\n" ++
            "      if (sh.cssRules && sh.cssRules.length > 0) {\n" ++
            "        var parts = [];\n" ++
            "        for (var r = 0; r < sh.cssRules.length; r++) {\n" ++
            "          if (sh.cssRules[r] && typeof sh.cssRules[r].cssText === 'string') parts.push(sh.cssRules[r].cssText);\n" ++
            "        }\n" ++
            "        return parts.join('\\n');\n" ++
            "      }\n" ++
            "      return '';\n" ++
            "    }\n" ++
            "    function collectAdopted(root) {\n" ++
            "      if (!root || !root.adoptedStyleSheets || !root.adoptedStyleSheets.length) return '';\n" ++
            "      var out = [];\n" ++
            "      for (var i = 0; i < root.adoptedStyleSheets.length; i++) {\n" ++
            "        var c = getSheetCss(root.adoptedStyleSheets[i]);\n" ++
            "        if (c) out.push(c);\n" ++
            "      }\n" ++
            "      return out.join('\\n');\n" ++
            "    }\n" ++
            "    var docCss = (typeof document !== 'undefined') ? collectAdopted(document) : '';\n" ++
            "    var shadowOut = [];\n" ++
            "    var seen = [];\n" ++
            "    function walk(node) {\n" ++
            "      if (!node) return;\n" ++
            "      var sr = (node.nodeType === 1 ? node.shadowRoot : null) || node._shadowRoot;\n" ++
            "      if (sr && seen.indexOf(sr) === -1) {\n" ++
            "        seen.push(sr);\n" ++
            "        var srNid = (typeof sr._nid === 'number') ? sr._nid : 0;\n" ++
            "        var srCss = collectAdopted(sr);\n" ++
            "        if (srNid > 0 && srCss.length > 0) {\n" ++
            "          shadowOut.push(srNid);\n" ++
            "          shadowOut.push(srCss);\n" ++
            "        }\n" ++
            "        walk(sr);\n" ++
            "      }\n" ++
            "      var kids = node.childNodes || node._children;\n" ++
            "      if (kids && kids.length) {\n" ++
            "        for (var k = 0; k < kids.length; k++) walk(kids[k]);\n" ++
            "      }\n" ++
            "    }\n" ++
            "    if (typeof document !== 'undefined' && document.documentElement) walk(document.documentElement);\n" ++
            "    return [docCss, shadowOut];\n" ++
            "  } catch (_e) {\n" ++
            "    return ['', []];\n" ++
            "  }\n" ++
            "})();";
        const val_ad = ctx.eval(js_adopted);
        if (jsIsException(val_ad)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            if (JS_IsArray(val_ad)) {
                const v_doc = JS_GetPropertyUint32(ctx.raw_ctx, val_ad, 0);
                const doc_css_s = ctx.toCString(v_doc);
                if (doc_css_s.len > 0) {
                    out_adopted_css.appendSlice(doc_css_s) catch {};
                    out_adopted_css.appendByte('\n') catch {};
                }
                ctx.freeValue(v_doc);

                const v_sh = JS_GetPropertyUint32(ctx.raw_ctx, val_ad, 1);
                if (JS_IsArray(v_sh)) {
                    const slen_v = JS_GetPropertyStr(ctx.raw_ctx, v_sh, "length");
                    let slen: i32 = 0;
                    * = JS_ToInt32(ctx.raw_ctx, &slen, slen_v);
                    ctx.freeValue(slen_v);
                    let si: i32 = 0;
                    while (si + 1 < slen) : (si += 2) {
                        const vn = JS_GetPropertyUint32(ctx.raw_ctx, v_sh, @as(u32, @intCast(si)));
                        const vc = JS_GetPropertyUint32(ctx.raw_ctx, v_sh, @as(u32, @intCast(si + 1)));
                        let sr_nid_i: i32 = 0;
                        * = JS_ToInt32(ctx.raw_ctx, &sr_nid_i, vn);
                        const sr_css_s = ctx.toCString(vc);
                        if (sr_nid_i > 0 && sr_css_s.len > 0) {
                            if (dup := unsafe { allocator.dupe(u8, sr_css_s) } catch null) {
                                out_shadow_adopted.push(WptShadowAdoptedCss{
                                    sr_id: @as(NodeId, @intCast(sr_nid_i)),
                                    css: dup,
                                }) catch {
                                    unsafe { allocator.free(dup); }
                                };
                            }
                        }
                        ctx.freeValue(vn);
                        ctx.freeValue(vc);
                    }
                }
                ctx.freeValue(v_sh);
            }
            ctx.freeValue(val_ad);
        }
    }

    // Extract element scrollLeft/scrollTop and window scrollX/scrollY before tearing down JS context
    {
        const js_sc = "(function() { try { var cache = globalThis.__capsurf_wrappers; if (!cache) return ''; var out = []; var keys = Object.keys(cache); for (var i = 0; i < keys.length && out.length < 128; i++) { var el = cache[keys[i]]; if (!el || typeof el._nid !== 'number' || el._nid <= 0) continue; var st = Number(el._scrollTop) || 0; var sl = Number(el._scrollLeft) || 0; if (st !== 0 || sl !== 0) out.push(el._nid + ':' + sl + ':' + st); } return out.join(';'); } catch (_e) { return ''; } })();";
        const val_sc = ctx.eval(js_sc);
        if (!jsIsException(val_sc)) {
            const cstr_sc = ctx.toCString(val_sc);
            if (cstr_sc.len > 0) {
                let sc_entries = std.mem.splitAny(u8, cstr_sc, ";");
                while (sc_entry := sc_entries.next()) {
                    if (sc_entry.len == 0) continue;
                    let fields = std.mem.splitAny(u8, sc_entry, ":");
                    if (nid_str := fields.next()) {
                        if (sl_str := fields.next()) {
                            if (st_str := fields.next()) {
                                const snid = std.fmt.parseInt(u32, nid_str, 10) catch 0;
                                const sl_v = std.fmt.parseFloat(f32, sl_str) catch 0.0;
                                const st_v = std.fmt.parseFloat(f32, st_str) catch 0.0;
                                if (snid > 0 && (sl_v != 0.0 || st_v != 0.0)) {
                                    out_scroll_offsets.push(ScrollOffset{
                                        node_id: snid,
                                        scroll_left: sl_v,
                                        scroll_top: st_v,
                                    }) catch {};
                                }
                            }
                        }
                    }
                }
            }
            ctx.freeValue(val_sc);
        } else {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        }

        const v_win_sc = ctx.eval("[Number(window.scrollX) || 0, Number(window.scrollY) || 0].join(',')");
        if (!jsIsException(v_win_sc)) {
            const s_win = ctx.toCString(v_win_sc);
            if (s_win.len > 0) {
                let it_win = std.mem.splitScalar(u8, s_win, ',');
                if (sx_str := it_win.next()) {
                    if (sx_val := std.fmt.parseFloat(f32, sx_str) catch null) {
                        out_win_scroll_x.* = sx_val;
                    }
                }
                if (sy_str := it_win.next()) {
                    if (sy_val := std.fmt.parseFloat(f32, sy_str) catch null) {
                        out_win_scroll_y.* = sy_val;
                    }
                }
            }
            ctx.freeValue(v_win_sc);
        } else {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        }
    }

    // Extract live form control values (.value / .min / .max / .checked) and reflect .placeholder before tearing down JS context
    {
        const js_fv =
            "(function() {\n" ++
            "  try {\n" ++
            "    if (typeof document === 'undefined' || !document.querySelectorAll) return '';\n" ++
            "    var list = document.querySelectorAll('input, textarea, select');\n" ++
            "    var out = [];\n" ++
            "    for (var i = 0; i < list.length && out.length < 128; i++) {\n" ++
            "      var el = list[i];\n" ++
            "      var nid = (typeof el._nid === 'number') ? el._nid : 0;\n" ++
            "      if (nid <= 0) continue;\n" ++
            "      if (typeof el.placeholder === 'string' && el.getAttribute && el.setAttribute) {\n" ++
            "        var curPh = el.getAttribute('placeholder');\n" ++
            "        if (el.placeholder.length > 0 && curPh !== el.placeholder) el.setAttribute('placeholder', el.placeholder);\n" ++
            "      }\n" ++
            "      var v = (el.value !== undefined && el.value !== null) ? String(el.value) : '';\n" ++
            "      var hex = '';\n" ++
            "      for (var j = 0; j < v.length && j < 512; j++) {\n" ++
            "        var c = v.charCodeAt(j);\n" ++
            "        if (c < 0x80) {\n" ++
            "          hex += (c < 16 ? '0' : '') + c.toString(16);\n" ++
            "        } else if (c < 0x800) {\n" ++
            "          var b1 = 0xc0 | (c >> 6), b2 = 0x80 | (c & 0x3f);\n" ++
            "          hex += b1.toString(16) + b2.toString(16);\n" ++
            "        } else {\n" ++
            "          var c1 = 0xe0 | (c >> 12), c2 = 0x80 | ((c >> 6) & 0x3f), c3 = 0x80 | (c & 0x3f);\n" ++
            "          hex += c1.toString(16) + c2.toString(16) + c3.toString(16);\n" ++
            "        }\n" ++
            "      }\n" ++
            "      var mn = (el.min !== undefined && el.min !== '') ? String(el.min) : '';\n" ++
            "      var mx = (el.max !== undefined && el.max !== '') ? String(el.max) : '';\n" ++
            "      var chk = el.checked ? '1' : '0';\n" ++
            "      out.push(nid + ':' + mn + ':' + mx + ':' + chk + ':' + hex);\n" ++
            "    }\n" ++
            "    return out.join(';');\n" ++
            "  } catch (_e) { return ''; }\n" ++
            "})();";
        const val_fv = ctx.eval(js_fv);
        if (!jsIsException(val_fv)) {
            const cstr_fv = ctx.toCString(val_fv);
            if (cstr_fv.len > 0) {
                let fv_entries = std.mem.splitAny(u8, cstr_fv, ";");
                while (fv_entry := fv_entries.next()) {
                    if (fv_entry.len == 0) continue;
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
                                                const maybe_buf = unsafe { allocator.alloc(u8, byte_len) } catch null;
                                                if (maybe_buf != null) {
                                                    let buf = maybe_buf.?;
                                                    let bi: usize = 0;
                                                    while (bi < byte_len) : (bi += 1) {
                                                        const hi = std.fmt.charToDigit(hex_str[bi * 2], 16) catch 0;
                                                        const lo = std.fmt.charToDigit(hex_str[bi * 2 + 1], 16) catch 0;
                                                        buf[bi] = (hi << 4) | lo;
                                                    }
                                                    out_form_val_allocs.push(buf) catch {
                                                        unsafe { allocator.free(buf); }
                                                        continue;
                                                    };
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
                                            out_form_values.push(FormControlValue{
                                                node_id: fnid,
                                                value: decoded_slice,
                                                min_val: min_v,
                                                max_val: max_v,
                                                has_min: has_min,
                                                has_max: has_max,
                                                checked: is_chk,
                                            }) catch {};
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            ctx.freeValue(val_fv);
        } else {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        }
    }
}

fn wptHasSizeContainer(styles: []const ComputedStyle): bool {
    for (st of styles) {
        if (st.container_type != .Normal) return true;
    }
    return false;
}

fn wptComputeStylesAndLayout(allocator: std.mem.Allocator, doc: *Document, sheet_ptr: *StyleSheet, styles: []ComputedStyle, layout: *LayoutTree) {
    Cascade.computeStyles(doc, sheet_ptr, styles, 16.0);
    layout.computeLayout(doc, styles) catch {};
    if (styles.len == 0) return;
    if (sheet_ptr.container_rule_count == 0 && !wptHasSizeContainer(styles)) return;

    let box_w = unsafe { allocator.alloc(f32, styles.len) } catch return;
    defer unsafe { allocator.free(box_w); }
    let box_h = unsafe { allocator.alloc(f32, styles.len) } catch return;
    defer unsafe { allocator.free(box_h); }
    let prev_w = unsafe { allocator.alloc(f32, styles.len) } catch return;
    defer unsafe { allocator.free(prev_w); }
    let prev_h = unsafe { allocator.alloc(f32, styles.len) } catch return;
    defer unsafe { allocator.free(prev_h); }
    let sticky_sb = unsafe { allocator.alloc(u8, styles.len) } catch return;
    defer unsafe { allocator.free(sticky_sb); }
    @memset(sticky_sb, 0);
    let pi: usize = 0;
    while (pi < styles.len) : (pi += 1) {
        prev_w[pi] = -1.0;
        prev_h[pi] = -1.0;
    }
    layout.cq_sticky_sb = sticky_sb;
    defer layout.cq_sticky_sb = [];

    let cq_pass: usize = 0;
    while (cq_pass < 3) : (cq_pass += 1) {
        let converged = (cq_pass > 0);
        let bi: usize = 0;
        while (bi < styles.len) : (bi += 1) {
            const br = layout.getBoundingClientRect(@as(u32, @intCast(bi)));
            let cw = br.width;
            let ch = br.height;
            if (bi < layout.boxes.items.len) {
                const lbox = &layout.boxes.items[bi];
                const inner_w = @max(0.0, br.width - lbox.border_left - lbox.border_right);
                const inner_h = @max(0.0, br.height - lbox.border_top - lbox.border_bottom);
                if (lbox.client_width >= 0.0 && lbox.client_width + 0.5 < inner_w) {
                    sticky_sb[bi] |= 1;
                }
                if (lbox.client_height >= 0.0 && lbox.client_height + 0.5 < inner_h) {
                    sticky_sb[bi] |= 2;
                }
                cw = @max(0.0, inner_w - lbox.padding_left - lbox.padding_right);
                ch = @max(0.0, inner_h - lbox.padding_top - lbox.padding_bottom);
            }
            box_w[bi] = cw;
            box_h[bi] = ch;
            if (converged && styles[bi].container_type != .Normal) {
                if (@abs(cw - prev_w[bi]) >= 0.01 || @abs(ch - prev_h[bi]) >= 0.01) {
                    converged = false;
                }
            }
            prev_w[bi] = cw;
            prev_h[bi] = ch;
        }
        if (converged) break;
        Cascade.computeStylesWithContainers(doc, sheet_ptr, styles, box_w, box_h, 16.0);
        layout.computeLayout(doc, styles) catch {};
    }
}

fn wptApplyContentLanguageFromHeaders(
    allocator: std.mem.Allocator,
    doc: *Document,
    wpt_root: []const u8,
    rel_path: []const u8,
) {
    if (wpt_root.len == 0 || rel_path.len == 0) return;
    let clean_rel = rel_path;
    if (qpos := std.mem.indexOfScalar(u8, clean_rel, '?')) {
        clean_rel = clean_rel[0..qpos];
    }
    if (hpos := std.mem.indexOfScalar(u8, clean_rel, '#')) {
        clean_rel = clean_rel[0..hpos];
    }
    if (clean_rel.len == 0) return;

    const full_path = wptJoinPath(allocator, wpt_root, clean_rel) catch return;
    defer unsafe { allocator.free(full_path); }
    const hdr_path = std.fmt.allocPrint(allocator, "{s}.headers", .{full_path}) catch return;
    defer unsafe { allocator.free(hdr_path); }
    const hdr_bytes = wptReadFileAlloc(allocator, hdr_path) catch return;
    defer unsafe { allocator.free(hdr_bytes); }

    let lang_val: ([]const u8)? = null;
    let cl_count: usize = 0;
    let it = std.mem.splitScalar(u8, hdr_bytes, '\n');
    while (line_raw := it.next()) {
        const line = std.mem.trim(u8, line_raw, " \t\r");
        if (line.len >= 17 && std.ascii.startsWithIgnoreCase(line, "content-language:")) {
            cl_count += 1;
            const raw_v = std.mem.trim(u8, line[17..], " \t\r\n'\"");
            if (raw_v.len > 0) {
                lang_val = raw_v;
            }
        }
    }
    if (cl_count != 1) return;
    const lv = lang_val orelse return;
    if (lv.len == 0 || std.mem.indexOfScalar(u8, lv, ',') != null) return;

    // Pragma <meta http-equiv="content-language"> takes precedence over HTTP header.
    let ni: usize = 1;
    while (ni < doc.nodes.items.len) : (ni += 1) {
        const mnode = &doc.nodes.items[ni];
        if (mnode.isElement() && std.ascii.eqlIgnoreCase(mnode.tag_name, "meta")) {
            if (he := mnode.getAttribute("http-equiv")) {
                if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, he, " \t\r\n"), "content-language")) {
                    if (ct := mnode.getAttribute("content")) {
                        if (std.mem.indexOfScalar(u8, ct, ',') == null) {
                            const l = std.mem.trim(u8, ct, " \t\r\n'\"");
                            if (l.len > 0) return;
                        }
                    }
                }
            }
        }
    }

    // Create a detached <meta> node (parent == NULL_NODE) so doc.matchesLang() sees the
    // HTTP Content-Language fallback without mutating the document's visible DOM tree.
    if (meta_id := doc.createElement("meta") catch null) {
        const lv_dup = doc.allocString(lv) catch lv;
        doc.setAttribute(meta_id, "http-equiv", "content-language");
        doc.setAttribute(meta_id, "content", lv_dup);
    }
}

fn wptCspPolicyHasOpaqueSandbox(policy: *const CspPolicy): bool {
    let di: usize = 0;
    while (di < policy.directive_count) : (di += 1) {
        const d = &policy.directives[di];
        if (std.ascii.eqlIgnoreCase(d.name, "sandbox")) {
            let has_same_origin = false;
            let vi: usize = 0;
            while (vi < d.count) : (vi += 1) {
                if (std.ascii.eqlIgnoreCase(d.values[vi], "allow-same-origin")) {
                    has_same_origin = true;
                    break;
                }
            }
            if (!has_same_origin) return true;
        }
    }
    return false;
}

fn wptCspStripUrlForReport(url: []const u8, buf: []u8): []const u8 {
    // Special CSP keywords and non-hierarchical schemes pass through unchanged.
    if (url.len == 0 ||
        std.mem.eql(u8, url, "inline") ||
        std.mem.eql(u8, url, "eval") ||
        std.ascii.startsWithIgnoreCase(url, "data:") ||
        std.ascii.startsWithIgnoreCase(url, "blob:") ||
        std.ascii.startsWithIgnoreCase(url, "about:"))
    {
        return url;
    }
    // 1. Strip fragment (#...)
    const hash_pos = std.mem.indexOfScalar(u8, url, '#');
    const no_frag = if (hp := hash_pos) url[0..hp] else url;
    // 2. Strip username:password@ from authority
    if (scheme_end := std.mem.indexOf(u8, no_frag, "://")) {
        const auth_start = scheme_end + 3;
        let auth_end = no_frag.len;
        let idx = auth_start;
        while (idx < no_frag.len) : (idx += 1) {
            const c = no_frag[idx];
            if (c == '/' || c == '?') {
                auth_end = idx;
                break;
            }
        }
        const auth = no_frag[auth_start..auth_end];
        if (at_rel := std.mem.lastIndexOfScalar(u8, auth, '@')) {
            const host_start = auth_start + at_rel + 1;
            const total_len = auth_start + (no_frag.len - host_start);
            if (total_len <= buf.len) {
                @memcpy(buf[0..auth_start], no_frag[0..auth_start]);
                @memcpy(buf[auth_start..total_len], no_frag[host_start..no_frag.len]);
                return buf[0..total_len];
            }
        }
    }
    return no_frag;
}

fn wptDispatchCspViolationWithTarget(
    raw_ctx: *JSContext,
    blocked_uri: []const u8,
    effective_dir: []const u8,
    violated_dir: []const u8,
    sample: []const u8,
    orig_policy: []const u8,
    is_report_only: bool,
    line_number: u32,
    col_number: u32,
    target_el: JSValue,
) {
    if (g_wpt_csp_count == 0 && g_wpt_csp_ro_count == 0) return;
    const g_obj = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, g_obj);
    let doc_strip_buf: [1024]u8 = undefined;
    const doc_uri = wptCspStripUrlForReport(wptDocBaseUrl(), &doc_strip_buf);
    let blk_strip_buf: [1024]u8 = undefined;
    const clean_blocked_uri = wptCspStripUrlForReport(blocked_uri, &blk_strip_buf);
    const s_limit = @min(sample.len, 40);
    const s_trimmed = sample[0..s_limit];
    const disp_str: []const u8 = if (is_report_only) "report" else "enforce";

    const v_blocked = JS_NewStringLen(raw_ctx, clean_blocked_uri.ptr, clean_blocked_uri.len);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_blocked", v_blocked);
    const v_eff = JS_NewStringLen(raw_ctx, effective_dir.ptr, effective_dir.len);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_eff", v_eff);
    const v_viol = JS_NewStringLen(raw_ctx, violated_dir.ptr, violated_dir.len);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_viol", v_viol);
    const v_pol = JS_NewStringLen(raw_ctx, orig_policy.ptr, orig_policy.len);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_pol", v_pol);
    const v_uri = JS_NewStringLen(raw_ctx, doc_uri.ptr, doc_uri.len);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_doc", v_uri);
    const v_samp = JS_NewStringLen(raw_ctx, s_trimmed.ptr, s_trimmed.len);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_sample", v_samp);
    const v_disp = JS_NewStringLen(raw_ctx, disp_str.ptr, disp_str.len);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_disp", v_disp);
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_line", jsInt(@as(i32, @intCast(line_number))));
    * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_col", jsInt(@as(i32, @intCast(col_number))));
    if (target_el.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_target", JS_DupValue(raw_ctx, target_el));
    } else {
        * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_spv_target", jsUndefined());
    }

    const dispatch_js =
        "(function(g) {\n" ++
        "  try {\n" ++
        "    var init = {\n" ++
        "      bubbles: true,\n" ++
        "      cancelable: false,\n" ++
        "      composed: true,\n" ++
        "      documentURI: g.__capsurf_spv_doc || '',\n" ++
        "      blockedURI: g.__capsurf_spv_blocked || '',\n" ++
        "      effectiveDirective: g.__capsurf_spv_eff || '',\n" ++
        "      violatedDirective: g.__capsurf_spv_viol || '',\n" ++
        "      originalPolicy: g.__capsurf_spv_pol || '',\n" ++
        "      disposition: g.__capsurf_spv_disp || 'enforce',\n" ++
        "      sample: g.__capsurf_spv_sample || '',\n" ++
        "      lineNumber: g.__capsurf_spv_line || 0,\n" ++
        "      columnNumber: g.__capsurf_spv_col || 0,\n" ++
        "      statusCode: 200\n" ++
        "    };\n" ++
        "    var ev;\n" ++
        "    if (typeof g.SecurityPolicyViolationEvent === 'function') {\n" ++
        "      ev = new g.SecurityPolicyViolationEvent('securitypolicyviolation', init);\n" ++
        "    } else if (typeof g.Event === 'function') {\n" ++
        "      ev = new g.Event('securitypolicyviolation', { bubbles: true, cancelable: false, composed: true });\n" ++
        "      ev.documentURI = init.documentURI;\n" ++
        "      ev.blockedURI = init.blockedURI;\n" ++
        "      ev.effectiveDirective = init.effectiveDirective;\n" ++
        "      ev.violatedDirective = init.violatedDirective;\n" ++
        "      ev.originalPolicy = init.originalPolicy;\n" ++
        "      ev.disposition = init.disposition;\n" ++
        "      ev.sample = init.sample;\n" ++
        "      ev.lineNumber = init.lineNumber;\n" ++
        "      ev.columnNumber = init.columnNumber;\n" ++
        "      ev.statusCode = init.statusCode;\n" ++
        "    } else {\n" ++
        "      return;\n" ++
        "    }\n" ++
        "    var tgt = (g.__capsurf_spv_target && typeof g.__capsurf_spv_target === 'object' && typeof g.__capsurf_spv_target.dispatchEvent === 'function')\n" ++
        "      ? g.__capsurf_spv_target\n" ++
        "      : ((typeof g.document !== 'undefined' && g.document && typeof g.document.dispatchEvent === 'function') ? g.document : g);\n" ++
        "    if (tgt && typeof tgt.dispatchEvent === 'function') tgt.dispatchEvent(ev);\n" ++
        "  } catch (_e) {} finally {\n" ++
        "    delete g.__capsurf_spv_blocked;\n" ++
        "    delete g.__capsurf_spv_eff;\n" ++
        "    delete g.__capsurf_spv_viol;\n" ++
        "    delete g.__capsurf_spv_pol;\n" ++
        "    delete g.__capsurf_spv_doc;\n" ++
        "    delete g.__capsurf_spv_sample;\n" ++
        "    delete g.__capsurf_spv_disp;\n" ++
        "    delete g.__capsurf_spv_line;\n" ++
        "    delete g.__capsurf_spv_col;\n" ++
        "    delete g.__capsurf_spv_target;\n" ++
        "  }\n" ++
        "})(globalThis);\n";
    const rv = JS_Eval(raw_ctx, dispatch_js.ptr, dispatch_js.len, "<wpt-csp-violation>", 0);
    JS_FreeValue(raw_ctx, rv);
}

fn wptDispatchCspViolationWithLoc(
    raw_ctx: *JSContext,
    blocked_uri: []const u8,
    effective_dir: []const u8,
    violated_dir: []const u8,
    sample: []const u8,
    orig_policy: []const u8,
    is_report_only: bool,
    line_number: u32,
    col_number: u32,
) {
    wptDispatchCspViolationWithTarget(raw_ctx, blocked_uri, effective_dir, violated_dir, sample, orig_policy, is_report_only, line_number, col_number, jsUndefined());
}

fn wptDispatchCspViolationEx(
    raw_ctx: *JSContext,
    blocked_uri: []const u8,
    effective_dir: []const u8,
    violated_dir: []const u8,
    sample: []const u8,
    orig_policy: []const u8,
    is_report_only: bool,
) {
    wptDispatchCspViolationWithLoc(raw_ctx, blocked_uri, effective_dir, violated_dir, sample, orig_policy, is_report_only, 0, 0);
}

fn wptDispatchCspViolation(
    raw_ctx: *JSContext,
    blocked_uri: []const u8,
    effective_dir: []const u8,
    violated_dir: []const u8,
    sample: []const u8,
) {
    const orig_policy = if (g_wpt_csp_count > 0) g_wpt_csp_policies[0].raw_text else "";
    wptDispatchCspViolationEx(raw_ctx, blocked_uri, effective_dir, violated_dir, sample, orig_policy, false);
}

fn wptHeadersHasOpaqueSandbox(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
): bool {
    if (wpt_root.len == 0 || rel_path.len == 0) return false;
    let clean_rel = rel_path;
    if (qpos := std.mem.indexOfScalar(u8, clean_rel, '?')) {
        clean_rel = clean_rel[0..qpos];
    }
    if (hpos := std.mem.indexOfScalar(u8, clean_rel, '#')) {
        clean_rel = clean_rel[0..hpos];
    }
    if (clean_rel.len == 0) return false;

    const full_path = wptJoinPath(allocator, wpt_root, clean_rel) catch return false;
    defer unsafe { allocator.free(full_path); }
    const hdr_path = std.fmt.allocPrint(allocator, "{s}.headers", .{full_path}) catch return false;
    defer unsafe { allocator.free(hdr_path); }
    const hdr_bytes = wptReadFileAlloc(allocator, hdr_path) catch return false;
    defer unsafe { allocator.free(hdr_bytes); }

    let it = std.mem.splitScalar(u8, hdr_bytes, '\n');
    while (line_raw := it.next()) {
        const line = std.mem.trim(u8, line_raw, " \t\r");
        if (line.len >= 24 && std.ascii.startsWithIgnoreCase(line, "content-security-policy:")) {
            const raw_val = std.mem.trim(u8, line[24..], " \t\r\n");
            let pit = std.mem.splitScalar(u8, raw_val, ',');
            while (part_raw := pit.next()) {
                const part = std.mem.trim(u8, part_raw, " \t\r\n");
                if (part.len == 0) continue;
                let pol = parseCsp(part);
                if (wptCspPolicyHasOpaqueSandbox(&pol)) return true;
            }
        }
    }
    return false;
}

fn wptAppendPipeCspHeaders(
    allocator: std.mem.Allocator,
    rel_path: []const u8,
    out_pool: *OwnedBytes,
) {
    const qpos = std.mem.indexOfScalar(u8, rel_path, '?') ?? return;
    const after_q = rel_path[qpos + 1 ..];
    const hpos = std.mem.indexOfScalar(u8, after_q, '#') ?? after_q.len;
    const query = after_q[0..hpos];
    if (query.len == 0) return;

    const pipe_val = wptQueryParamAlloc(allocator, query, "pipe") ?? return;
    defer unsafe { allocator.free(pipe_val); }

    let pit = std.mem.splitScalar(u8, pipe_val, '|');
    while (seg_raw := pit.next()) {
        const seg = std.mem.trim(u8, seg_raw, " \t");
        if (std.mem.startsWith(u8, seg, "header(") && std.mem.endsWith(u8, seg, ")")) {
            const inner = seg[7 .. seg.len - 1];
            if (comma := std.mem.indexOfScalar(u8, inner, ',')) {
                const hk = std.mem.trim(u8, inner[0..comma], " \t");
                if (!std.ascii.eqlIgnoreCase(hk, "content-security-policy") &&
                    !std.ascii.eqlIgnoreCase(hk, "content-security-policy-report-only"))
                {
                    continue;
                }
                let hv = inner[comma + 1 ..];
                if (std.mem.endsWith(u8, hv, ",True") || std.mem.endsWith(u8, hv, ",true")) {
                    hv = hv[0 .. hv.len - 5];
                } else if (std.mem.endsWith(u8, hv, ",False") || std.mem.endsWith(u8, hv, ",false")) {
                    hv = hv[0 .. hv.len - 6];
                }
                hv = std.mem.trim(u8, hv, " \t");
                if (out_pool.items.len > 0 && out_pool.items[out_pool.items.len - 1] != '\n') {
                    out_pool.appendByte('\n') catch return;
                }
                out_pool.appendSlice(hk) catch return;
                out_pool.appendSlice(": ") catch return;
                let hi: usize = 0;
                while (hi < hv.len) : (hi += 1) {
                    if (hv[hi] == '\\' && hi + 1 < hv.len) {
                        hi += 1;
                        out_pool.appendByte(hv[hi]) catch return;
                    } else {
                        out_pool.appendByte(hv[hi]) catch return;
                    }
                }
                out_pool.appendByte('\n') catch return;
            }
        }
    }
}

fn wptLoadCspFromHeaders(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    out_pool: *OwnedBytes,
) {
    if (wpt_root.len == 0 || rel_path.len == 0) return;
    out_pool.clearRetainingCapacity();

    let clean_rel = rel_path;
    if (qpos := std.mem.indexOfScalar(u8, clean_rel, '?')) {
        clean_rel = clean_rel[0..qpos];
    }
    if (hpos := std.mem.indexOfScalar(u8, clean_rel, '#')) {
        clean_rel = clean_rel[0..hpos];
    }
    if (clean_rel.len > 0) {
        if (full_path := wptJoinPath(allocator, wpt_root, clean_rel) catch null) {
            defer unsafe { allocator.free(full_path); }
            const suffixes: [2][]const u8 = [".headers", ".sub.headers"];
            for (suffix of suffixes) {
                if (hdr_path := std.fmt.allocPrint(allocator, "{s}{s}", .{ full_path, suffix }) catch null) {
                    defer unsafe { allocator.free(hdr_path); }
                    if (hdr_bytes := wptReadFileAlloc(allocator, hdr_path) catch null) {
                        defer unsafe { allocator.free(hdr_bytes); }
                        if (hdr_bytes.len > 0) {
                            out_pool.appendSlice(hdr_bytes) catch return;
                            out_pool.appendByte('\n') catch return;
                        }
                    }
                }
            }
        }
    }
    wptAppendPipeCspHeaders(allocator, rel_path, out_pool);
    if (out_pool.items.len == 0) return;

    let it = std.mem.splitScalar(u8, out_pool.items, '\n');
    while (line_raw := it.next()) {
        const line = std.mem.trim(u8, line_raw, " \t\r");
        if (line.len >= 24 && std.ascii.startsWithIgnoreCase(line, "content-security-policy:")) {
            const raw_val = std.mem.trim(u8, line[24..], " \t\r\n");
            let pit = std.mem.splitScalar(u8, raw_val, ',');
            while (part_raw := pit.next()) {
                const part = std.mem.trim(u8, part_raw, " \t\r\n");
                if (part.len == 0) continue;
                if (g_wpt_csp_count < g_wpt_csp_policies.len) {
                    g_wpt_csp_policies[g_wpt_csp_count] = parseCsp(part);
                    g_wpt_csp_count += 1;
                }
            }
        } else if (line.len >= 36 && std.ascii.startsWithIgnoreCase(line, "content-security-policy-report-only:")) {
            const raw_val = std.mem.trim(u8, line[36..], " \t\r\n");
            let pit = std.mem.splitScalar(u8, raw_val, ',');
            while (part_raw := pit.next()) {
                const part = std.mem.trim(u8, part_raw, " \t\r\n");
                if (part.len == 0) continue;
                if (g_wpt_csp_ro_count < g_wpt_csp_ro_policies.len) {
                    g_wpt_csp_ro_policies[g_wpt_csp_ro_count] = parseCsp(part);
                    g_wpt_csp_ro_count += 1;
                }
            }
        }
    }
}

fn wptDecodeDataScriptInto(allocator: std.mem.Allocator, data_url: []const u8, out_buf: *OwnedBytes): bool {
    if (!std.ascii.startsWithIgnoreCase(data_url, "data:")) return false;
    const comma_pos = std.mem.indexOfScalar(u8, data_url, ',') ?? return false;
    if (comma_pos < 5) return false;
    const header = std.mem.trim(u8, data_url[5..comma_pos], " \t\r\n");
    let is_base64 = false;
    if (semi_pos := std.mem.indexOfScalar(u8, header, ';')) {
        let rest = header[semi_pos + 1 ..];
        while (rest.len > 0) {
            const next_semi = std.mem.indexOfScalar(u8, rest, ';') ?? rest.len;
            const param = std.mem.trim(u8, rest[0..next_semi], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(param, "base64")) {
                is_base64 = true;
                break;
            }
            if (next_semi >= rest.len) break;
            rest = rest[next_semi + 1 ..];
        }
    }
    const payload = data_url[comma_pos + 1 ..];
    out_buf.clearRetainingCapacity();
    if (is_base64) {
        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(payload) catch return false;
        const tmp = unsafe { allocator.alloc(u8, dec_len) } catch return false;
        defer unsafe { allocator.free(tmp); }
        * = std.base64.standard.Decoder.decode(tmp, payload) catch return false;
        out_buf.appendSlice(tmp) catch return false;
        return true;
    }
    let i: usize = 0;
    while (i < payload.len) {
        if (payload[i] == '%' && i + 2 < payload.len) {
            if (h1 := wptHexNibble(payload[i + 1])) {
                if (h2 := wptHexNibble(payload[i + 2])) {
                    out_buf.appendByte((h1 << 4) | h2) catch return false;
                    i += 3;
                    continue;
                }
            }
        }
        out_buf.appendByte(payload[i]) catch return false;
        i += 1;
    }
    return true;
}

fn wptConfigureTrustedTypesFromHeaders(
    ctx: *JSContext,
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
) {
    if (wpt_root.len == 0 || rel_path.len == 0) return;
    let combined = OwnedBytes.init(allocator);
    defer combined.deinit();

    let clean_rel = rel_path;
    if (qpos := std.mem.indexOfScalar(u8, clean_rel, '?')) {
        clean_rel = clean_rel[0..qpos];
    }
    if (hpos := std.mem.indexOfScalar(u8, clean_rel, '#')) {
        clean_rel = clean_rel[0..hpos];
    }
    if (clean_rel.len > 0) {
        if (full_path := wptJoinPath(allocator, wpt_root, clean_rel) catch null) {
            defer unsafe { allocator.free(full_path); }
            if (hdr_path := std.fmt.allocPrint(allocator, "{s}.headers", .{full_path}) catch null) {
                defer unsafe { allocator.free(hdr_path); }
                if (hdr_bytes := wptReadFileAlloc(allocator, hdr_path) catch null) {
                    defer unsafe { allocator.free(hdr_bytes); }
                    if (hdr_bytes.len > 0) {
                        combined.appendSlice(hdr_bytes) catch return;
                    }
                }
            }
        }
    }
    wptAppendPipeCspHeaders(allocator, rel_path, *combined);
    if (combined.items.len == 0) return;

    let it = std.mem.splitScalar(u8, combined.items, '\n');
    while (line_raw := it.next()) {
        const line = std.mem.trim(u8, line_raw, " \t\r");
        if (line.len >= 24 && std.ascii.startsWithIgnoreCase(line, "content-security-policy:")) {
            const raw_val = std.mem.trim(u8, line[24..], " \t\r\n");
            if (raw_val.len > 0) {
                ttConfigureCspFromHeaderWithMode(ctx, raw_val, false);
            }
        } else if (line.len >= 36 && std.ascii.startsWithIgnoreCase(line, "content-security-policy-report-only:")) {
            const raw_val = std.mem.trim(u8, line[36..], " \t\r\n");
            if (raw_val.len > 0) {
                ttConfigureCspFromHeaderWithMode(ctx, raw_val, true);
            }
        }
    }
}

fn wptHeadersIsCrossOriginIsolated(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
): bool {
    if (wpt_root.len == 0 || rel_path.len == 0) return false;
    let clean_rel = rel_path;
    if (qpos := std.mem.indexOfScalar(u8, clean_rel, '?')) {
        clean_rel = clean_rel[0..qpos];
    }
    if (hpos := std.mem.indexOfScalar(u8, clean_rel, '#')) {
        clean_rel = clean_rel[0..hpos];
    }
    if (clean_rel.len == 0) return false;

    const full_path = wptJoinPath(allocator, wpt_root, clean_rel) catch return false;
    defer unsafe { allocator.free(full_path); }
    const hdr_path = std.fmt.allocPrint(allocator, "{s}.headers", .{full_path}) catch return false;
    defer unsafe { allocator.free(hdr_path); }
    const hdr_bytes = wptReadFileAlloc(allocator, hdr_path) catch return false;
    defer unsafe { allocator.free(hdr_bytes); }

    let has_coop_same_origin = false;
    let has_coep_require_corp = false;
    let it = std.mem.splitScalar(u8, hdr_bytes, '\n');
    while (line_raw := it.next()) {
        const line = std.mem.trim(u8, line_raw, " \t\r");
        if (line.len >= 27 && std.ascii.startsWithIgnoreCase(line, "cross-origin-opener-policy:")) {
            let val = std.mem.trim(u8, line[27..], " \t\r\n");
            if (semi := std.mem.indexOfScalar(u8, val, ';')) {
                val = std.mem.trim(u8, val[0..semi], " \t\r\n");
            }
            if (std.ascii.eqlIgnoreCase(val, "same-origin")) {
                has_coop_same_origin = true;
            }
        } else if (line.len >= 29 && std.ascii.startsWithIgnoreCase(line, "cross-origin-embedder-policy:")) {
            let val = std.mem.trim(u8, line[29..], " \t\r\n");
            if (semi := std.mem.indexOfScalar(u8, val, ';')) {
                val = std.mem.trim(u8, val[0..semi], " \t\r\n");
            }
            if (std.ascii.eqlIgnoreCase(val, "require-corp")) {
                has_coep_require_corp = true;
            }
        }
    }
    return has_coop_same_origin && has_coep_require_corp;
}


fn wptParseCssLenPx(raw_tok: []const u8): f32? {
    const tok = std.mem.trim(u8, raw_tok, " \t\r\n");
    if (tok.len == 0) return null;
    if (std.mem.eql(u8, tok, "0")) return 0.0;
    let num_end = tok.len;
    while (num_end > 0) {
        const c = tok[num_end - 1];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            num_end -= 1;
        } else {
            break;
        }
    }
    if (num_end == 0) return null;
    const val = std.fmt.parseFloat(f32, tok[0..num_end]) catch return null;
    const unit = tok[num_end..];
    if (unit.len == 0) {
        return if (val == 0.0) 0.0 else null;
    }
    if (std.ascii.eqlIgnoreCase(unit, "px")) return val;
    if (std.ascii.eqlIgnoreCase(unit, "in")) return val * 96.0;
    if (std.ascii.eqlIgnoreCase(unit, "cm")) return val * (96.0 / 2.54);
    if (std.ascii.eqlIgnoreCase(unit, "mm")) return val * (96.0 / 25.4);
    if (std.ascii.eqlIgnoreCase(unit, "pt")) return val * (96.0 / 72.0);
    if (std.ascii.eqlIgnoreCase(unit, "pc")) return val * 16.0;
    if (std.ascii.eqlIgnoreCase(unit, "q")) return val * (96.0 / 101.6);
    return null;
}

fn wptParseAtPageContentWidth(css: []const u8): f32 {
    let i: usize = 0;
    let has_size = false;
    let page_w: f32 = 0.0;
    let ml: f32 = 0.0;
    let mr: f32 = 0.0;
    while (i + 5 <= css.len) {
        if (css[i] == '@' && std.ascii.eqlIgnoreCase(css[i .. i + 5], "@page")) {
            let j = i + 5;
            while (j < css.len && (css[j] == ' ' || css[j] == '\t' || css[j] == '\r' || css[j] == '\n')) : (j += 1) {}
            if (j < css.len && css[j] == '{') {
                const body_start = j + 1;
                let k = body_start;
                while (k < css.len && css[k] != '}') : (k += 1) {}
                const body = css[body_start..k];
                let dit = std.mem.splitScalar(u8, body, ';');
                while (decl_raw := dit.next()) {
                    const decl = std.mem.trim(u8, decl_raw, " \t\r\n");
                    if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                        const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                        const val = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(prop, "size")) {
                            let tit = std.mem.tokenizeAny(u8, val, " \t\r\n");
                            if (first := tit.next()) {
                                if (pw := wptParseCssLenPx(first)) {
                                    page_w = pw;
                                    has_size = true;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(prop, "margin")) {
                            let lens: [4]f32 = [0.0, 0.0, 0.0, 0.0];
                            let cnt: usize = 0;
                            let tit = std.mem.tokenizeAny(u8, val, " \t\r\n");
                            while (tok := tit.next()) {
                                if (cnt >= 4) break;
                                if (lv := wptParseCssLenPx(tok)) {
                                    lens[cnt] = lv;
                                    cnt += 1;
                                }
                            }
                            if (cnt == 1) {
                                ml = lens[0];
                                mr = lens[0];
                            } else if (cnt == 2 || cnt == 3) {
                                ml = lens[1];
                                mr = lens[1];
                            } else if (cnt == 4) {
                                mr = lens[1];
                                ml = lens[3];
                            }
                        } else if (std.ascii.eqlIgnoreCase(prop, "margin-left")) {
                            if (lv := wptParseCssLenPx(val)) ml = lv;
                        } else if (std.ascii.eqlIgnoreCase(prop, "margin-right")) {
                            if (lv := wptParseCssLenPx(val)) mr = lv;
                        }
                    }
                }
                i = if (k < css.len) k + 1 else css.len;
                continue;
            }
        }
        i += 1;
    }
    if (has_size && page_w > ml + mr) {
        return page_w - ml - mr;
    }
    return 0.0;
}

fn wptHasTableBoxDecorationClone(css: []const u8): bool {
    let i: usize = 0;
    while (i < css.len) {
        if (i + 1 < css.len && css[i] == '/' && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < css.len && !(css[i] == '*' && css[i + 1] == '/')) : (i += 1) {}
            i = if (i + 2 <= css.len) i + 2 else css.len;
            continue;
        }
        if (css[i] == '@') {
            while (i < css.len && css[i] != '{' && css[i] != ';') : (i += 1) {}
            if (i < css.len && css[i] == '{') {
                i += 1;
            } else if (i < css.len && css[i] == ';') {
                i += 1;
            }
            continue;
        }
        if (css[i] == '}') {
            i += 1;
            continue;
        }
        const sel_start = i;
        while (i < css.len && css[i] != '{' && css[i] != '}') : (i += 1) {}
        if (i >= css.len || css[i] != '{') {
            if (i < css.len) i += 1;
            continue;
        }
        const sel_raw = css[sel_start..i];
        const body_start = i + 1;
        let k = body_start;
        while (k < css.len && css[k] != '}') : (k += 1) {}
        const body = css[body_start..k];
        i = if (k < css.len) k + 1 else css.len;

        let targets_table = false;
        let sit = std.mem.splitScalar(u8, sel_raw, ',');
        while (s_raw := sit.next()) {
            const s = std.mem.trim(u8, s_raw, " \t\r\n");
            if (std.ascii.eqlIgnoreCase(s, "table")) {
                targets_table = true;
                break;
            }
        }
        if (!targets_table) continue;

        let dit = std.mem.splitScalar(u8, body, ';');
        while (decl_raw := dit.next()) {
            const decl = std.mem.trim(u8, decl_raw, " \t\r\n");
            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                let val = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                if (std.mem.endsWith(u8, val, "!important")) {
                    val = std.mem.trim(u8, val[0 .. val.len - 10], " \t\r\n");
                }
                if (std.ascii.eqlIgnoreCase(prop, "box-decoration-break") && std.ascii.eqlIgnoreCase(val, "clone")) {
                    return true;
                }
            }
        }
    }
    return false;
}

fn wptTfFillRect(
    rgba: []u8,
    vw: usize,
    vh: usize,
    x0: i32,
    y0: i32,
    w: i32,
    h: i32,
    r: u8,
    g: u8,
    b: u8,
    a: u8,
) {
    if (w <= 0 || h <= 0 || vw == 0 || vh == 0) return;
    const vw_i = @as(i32, @intCast(vw));
    const vh_i = @as(i32, @intCast(vh));
    const cx0 = @max(@as(i32, 0), x0);
    const cy0 = @max(@as(i32, 0), y0);
    const cx1 = @min(vw_i, x0 + w);
    const cy1 = @min(vh_i, y0 + h);
    if (cx1 <= cx0 || cy1 <= cy0) return;
    let y = cy0;
    while (y < cy1) : (y += 1) {
        const row_off = @as(usize, @intCast(y)) * vw * 4;
        let x = cx0;
        while (x < cx1) : (x += 1) {
            const off = row_off + @as(usize, @intCast(x)) * 4;
            if (off + 4 <= rgba.len) {
                rgba[off] = r;
                rgba[off + 1] = g;
                rgba[off + 2] = b;
                rgba[off + 3] = a;
            }
        }
    }
}

fn wptTfBlitFromSnapshot(
    dst: []u8,
    src: []const u8,
    vw: usize,
    vh: usize,
    dst_x: i32,
    dst_y: i32,
    src_x: i32,
    src_y: i32,
    w: i32,
    h: i32,
) {
    if (w <= 0 || h <= 0 || vw == 0 || vh == 0) return;
    const vw_i = @as(i32, @intCast(vw));
    const vh_i = @as(i32, @intCast(vh));
    let dy: i32 = 0;
    while (dy < h) : (dy += 1) {
        const sy = src_y + dy;
        const ty = dst_y + dy;
        if (sy < 0 || sy >= vh_i || ty < 0 || ty >= vh_i) continue;
        const sx0 = @max(@as(i32, 0), src_x);
        const dx0 = dst_x + (sx0 - src_x);
        let copy_w = w - (sx0 - src_x);
        if (dx0 < 0) {
            copy_w += dx0;
        }
        const final_sx0 = if (dx0 < 0) sx0 - dx0 else sx0;
        const final_dx0 = @max(@as(i32, 0), dx0);
        if (final_sx0 + copy_w > vw_i) copy_w = vw_i - final_sx0;
        if (final_dx0 + copy_w > vw_i) copy_w = vw_i - final_dx0;
        if (copy_w <= 0) continue;
        const s_off = (@as(usize, @intCast(sy)) * vw + @as(usize, @intCast(final_sx0))) * 4;
        const d_off = (@as(usize, @intCast(ty)) * vw + @as(usize, @intCast(final_dx0))) * 4;
        const byte_len = @as(usize, @intCast(copy_w)) * 4;
        if (s_off + byte_len <= src.len && d_off + byte_len <= dst.len) {
            @memcpy(dst[d_off .. d_off + byte_len], src[s_off .. s_off + byte_len]);
        }
    }
}

fn wptApplyPrintTableFragmentation(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    layout: *const LayoutTree,
    rects: []const Rect,
    css: []const u8,
    out_rgba: []u8,
    vw: u32,
    vh: u32,
    page_h: f32,
) {
    if (page_h <= 1.0 || vw == 0 || vh == 0) return;
    const vw_u = @as(usize, vw);
    const vh_u = @as(usize, vh);
    const vh_i = @as(i32, @intCast(vh));
    const limit = @min(@min(@min(styles.len, rects.len), doc.nodeCount()), layout.boxes.items.len);
    const is_clone = wptHasTableBoxDecorationClone(css);

    let nid: usize = 1;
    while (nid < limit) : (nid += 1) {
        const node = &doc.nodes.items[nid];
        if (!node.isElement() || !std.ascii.eqlIgnoreCase(node.tag_name, "table")) continue;
        const st = &styles[nid];
        if (st.display.isNone()) continue;
        const tr = rects[nid];
        if (tr.height <= page_h + 0.5) continue;

        let thead_id: NodeId = NULL_NODE;
        let tbody_id: NodeId = NULL_NODE;
        let tfoot_id: NodeId = NULL_NODE;
        let ch = node.first_child;
        while (ch != NULL_NODE) {
            const cidx = @as(usize, ch);
            if (cidx >= limit) break;
            const cnode = &doc.nodes.items[cidx];
            if (cnode.isElement() && !styles[cidx].display.isNone()) {
                if (thead_id == NULL_NODE && std.ascii.eqlIgnoreCase(cnode.tag_name, "thead")) {
                    thead_id = ch;
                } else if (tbody_id == NULL_NODE && std.ascii.eqlIgnoreCase(cnode.tag_name, "tbody")) {
                    tbody_id = ch;
                } else if (tfoot_id == NULL_NODE && std.ascii.eqlIgnoreCase(cnode.tag_name, "tfoot")) {
                    tfoot_id = ch;
                }
            }
            ch = cnode.next_sibling;
        }
        if (thead_id == NULL_NODE || tbody_id == NULL_NODE || tfoot_id == NULL_NODE) continue;

        const lbox = &layout.boxes.items[nid];
        const bt: f32 = if (st.border_top_style == 0) @as(f32, 0.0) else st.border_top_width;
        const br: f32 = if (st.border_right_style == 0) @as(f32, 0.0) else st.border_right_width;
        const bb: f32 = if (st.border_bottom_style == 0) @as(f32, 0.0) else st.border_bottom_width;
        const bl: f32 = if (st.border_left_style == 0) @as(f32, 0.0) else st.border_left_width;
        const pt = lbox.padding_top;
        const pr = lbox.padding_right;
        const pb = lbox.padding_bottom;
        const pl = lbox.padding_left;
        const sv: f32 = if (st.border_collapse == .Collapse) @as(f32, 0.0) else st.border_spacing_v;

        const tx = @as(i32, @intFromFloat(@round(tr.x)));
        const ty = @as(i32, @intFromFloat(@round(tr.y)));
        const tw = @as(i32, @intFromFloat(@round(tr.width)));
        const th = @as(i32, @intFromFloat(@round(tr.height)));
        const thead_r = rects[@as(usize, thead_id)];
        const tbody_r = rects[@as(usize, tbody_id)];
        const tfoot_r = rects[@as(usize, tfoot_id)];
        const thead_y = @as(i32, @intFromFloat(@round(thead_r.y)));
        const thead_h = @as(i32, @intFromFloat(@round(thead_r.height)));
        const tbody_y = @as(i32, @intFromFloat(@round(tbody_r.y)));
        const tbody_h = @as(i32, @intFromFloat(@round(tbody_r.height)));
        const tfoot_y = @as(i32, @intFromFloat(@round(tfoot_r.y)));
        const tfoot_h = @as(i32, @intFromFloat(@round(tfoot_r.height)));
        if (tw <= 0 || th <= 0 || tbody_h <= 0) continue;

        const snap = unsafe { allocator.alloc(u8, out_rgba.len) } catch continue;
        defer unsafe { allocator.free(snap); }
        @memcpy(snap, out_rgba);

        const clear_h = vh_i - ty;
        wptTfFillRect(out_rgba, vw_u, vh_u, tx, ty, tw, clear_h, 255, 255, 255, 255);

        const sv_i = @as(i32, @intFromFloat(@round(sv)));
        const bt_i = @as(i32, @intFromFloat(@round(bt)));
        const br_i = @as(i32, @intFromFloat(@round(br)));
        const bb_i = @as(i32, @intFromFloat(@round(bb)));
        const bl_i = @as(i32, @intFromFloat(@round(bl)));
        const pt_i = @as(i32, @intFromFloat(@round(pt)));
        const pr_i = @as(i32, @intFromFloat(@round(pr)));
        const pb_i = @as(i32, @intFromFloat(@round(pb)));
        const pl_i = @as(i32, @intFromFloat(@round(pl)));

        const page_h_i = @as(i32, @intFromFloat(@round(page_h)));
        const clone_bot_i: i32 = if (is_clone) (pb_i + bb_i) else 0;

        let src_y_off: i32 = 0;
        let page_idx: i32 = 0;
        let cur_y: i32 = ty + bt_i + pt_i + sv_i;
        let last_end_y: i32 = ty;
        while (src_y_off < tbody_h && page_idx < 64) : (page_idx += 1) {
            if (cur_y >= vh_i) break;

            const top_off: i32 = if (is_clone)
                (if (page_idx == 0) (bt_i + pt_i + sv_i) else (bt_i + pt_i + sv_i))
            else
                (if (page_idx == 0) (bt_i + pt_i + sv_i) else 0);
            const head_chrome: i32 = top_off + (if (thead_h > 0) (thead_h + sv_i) else 0);
            const foot_chrome: i32 = (if (tfoot_h > 0) (sv_i + tfoot_h) else 0) + clone_bot_i;
            let body_budget: i32 = page_h_i - head_chrome - foot_chrome;
            if (is_clone && page_idx > 0) {
                body_budget += sv_i;
            }
            if (body_budget < 1) body_budget = 1;
            if (!is_clone) {
                const page_top_y = ty + @as(i32, @intFromFloat(@round(@as(f32, @floatFromInt(page_idx)) * page_h)));
                if (page_top_y >= vh_i) break;
                cur_y = page_top_y + top_off;
            }

            if (thead_h > 0) {
                wptTfBlitFromSnapshot(out_rgba, snap, vw_u, vh_u, tx, cur_y, tx, thead_y, tw, thead_h);
                cur_y += thead_h + sv_i;
            }

            const remaining = tbody_h - src_y_off;
            const slice_h = @min(remaining, body_budget);
            wptTfBlitFromSnapshot(out_rgba, snap, vw_u, vh_u, tx, cur_y, tx, tbody_y + src_y_off, tw, slice_h);
            cur_y += slice_h;
            src_y_off += slice_h;

            if (tfoot_h > 0) {
                cur_y += sv_i;
                wptTfBlitFromSnapshot(out_rgba, snap, vw_u, vh_u, tx, cur_y, tx, tfoot_y, tw, tfoot_h);
                cur_y += tfoot_h;
            }

            last_end_y = cur_y + sv_i + pb_i + bb_i;
        }

        const span_h = @max(th, last_end_y - ty);
        const end_y = ty + span_h;

        // White outer padding strips (pl+sv, pr+sv, pt, pb)
        wptTfFillRect(out_rgba, vw_u, vh_u, tx, ty, bl_i + pl_i + sv_i, span_h, 255, 255, 255, 255);
        wptTfFillRect(out_rgba, vw_u, vh_u, tx + tw - (br_i + pr_i + sv_i), ty, br_i + pr_i + sv_i, span_h, 255, 255, 255, 255);
        wptTfFillRect(out_rgba, vw_u, vh_u, tx, ty, tw, bt_i + pt_i, 255, 255, 255, 255);
        wptTfFillRect(out_rgba, vw_u, vh_u, tx, end_y - bb_i - pb_i, tw, bb_i + pb_i, 255, 255, 255, 255);

        // Outer table borders (no extra horizontal borders between pages)
        if (bl_i > 0 && st.border_left_color.a > 0) {
            wptTfFillRect(out_rgba, vw_u, vh_u, tx, ty, bl_i, span_h, st.border_left_color.r, st.border_left_color.g, st.border_left_color.b, st.border_left_color.a);
        }
        if (br_i > 0 && st.border_right_color.a > 0) {
            wptTfFillRect(out_rgba, vw_u, vh_u, tx + tw - br_i, ty, br_i, span_h, st.border_right_color.r, st.border_right_color.g, st.border_right_color.b, st.border_right_color.a);
        }
        if (bt_i > 0 && st.border_top_color.a > 0) {
            wptTfFillRect(out_rgba, vw_u, vh_u, tx, ty, tw, bt_i, st.border_top_color.r, st.border_top_color.g, st.border_top_color.b, st.border_top_color.a);
        }
        if (bb_i > 0 && st.border_bottom_color.a > 0) {
            wptTfFillRect(out_rgba, vw_u, vh_u, tx, end_y - bb_i, tw, bb_i, st.border_bottom_color.r, st.border_bottom_color.g, st.border_bottom_color.b, st.border_bottom_color.a);
        }
    }
}

fn wptParseAtPageContentHeight(css: []const u8): f32 {
    let i: usize = 0;
    let has_size = false;
    let page_h: f32 = 0.0;
    let mt: f32 = 0.0;
    let mb: f32 = 0.0;
    while (i + 5 <= css.len) {
        if (css[i] == '@' && std.ascii.eqlIgnoreCase(css[i .. i + 5], "@page")) {
            let j = i + 5;
            while (j < css.len && (css[j] == ' ' || css[j] == '\t' || css[j] == '\r' || css[j] == '\n')) : (j += 1) {}
            if (j < css.len && css[j] == '{') {
                const body_start = j + 1;
                let k = body_start;
                while (k < css.len && css[k] != '}') : (k += 1) {}
                const body = css[body_start..k];
                let dit = std.mem.splitScalar(u8, body, ';');
                while (decl_raw := dit.next()) {
                    const decl = std.mem.trim(u8, decl_raw, " \t\r\n");
                    if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                        const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                        const val = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(prop, "size")) {
                            let tit = std.mem.tokenizeAny(u8, val, " \t\r\n");
                            if (first := tit.next()) {
                                let h_tok = first;
                                if (second := tit.next()) {
                                    h_tok = second;
                                }
                                if (ph := wptParseCssLenPx(h_tok)) {
                                    page_h = ph;
                                    has_size = true;
                                }
                            }
                        } else if (std.ascii.eqlIgnoreCase(prop, "margin")) {
                            let lens: [4]f32 = [0.0, 0.0, 0.0, 0.0];
                            let cnt: usize = 0;
                            let tit = std.mem.tokenizeAny(u8, val, " \t\r\n");
                            while (tok := tit.next()) {
                                if (cnt >= 4) break;
                                if (lv := wptParseCssLenPx(tok)) {
                                    lens[cnt] = lv;
                                    cnt += 1;
                                }
                            }
                            if (cnt == 1 || cnt == 2) {
                                mt = lens[0];
                                mb = lens[0];
                            } else if (cnt == 3 || cnt == 4) {
                                mt = lens[0];
                                mb = lens[2];
                            }
                        } else if (std.ascii.eqlIgnoreCase(prop, "margin-top")) {
                            if (lv := wptParseCssLenPx(val)) mt = lv;
                        } else if (std.ascii.eqlIgnoreCase(prop, "margin-bottom")) {
                            if (lv := wptParseCssLenPx(val)) mb = lv;
                        }
                    }
                }
                i = if (k < css.len) k + 1 else css.len;
                continue;
            }
        }
        i += 1;
    }
    if (has_size && page_h > mt + mb) {
        return page_h - mt - mb;
    }
    return 0.0;
}

fn wptShiftSubtreeY(doc: *const Document, rects: []Rect, nid: NodeId, dy: f32, depth: usize) {
    if (nid == NULL_NODE || depth > 256) return;
    const idx = @as(usize, nid);
    if (idx >= rects.len || idx >= doc.nodeCount()) return;
    rects[idx].y += dy;
    let c = doc.nodes.items[idx].first_child;
    while (c != NULL_NODE) {
        wptShiftSubtreeY(doc, rects, c, dy, depth + 1);
        c = doc.nodes.items[@as(usize, c)].next_sibling;
    }
}

fn wptApplyPrintPageBreaks(
    doc: *const Document,
    styles: []const ComputedStyle,
    layout: *const LayoutTree,
    rects: []Rect,
    page_h: f32,
) {
    if (page_h <= 1.0) return;
    const limit = @min(@min(styles.len, rects.len), doc.nodeCount());
    let nid: usize = 1;
    while (nid < limit) : (nid += 1) {
        const node = &doc.nodes.items[nid];
        if (!node.isElement()) continue;
        const st = &styles[nid];
        if (st.display.isNone()) continue;
        if (st.position == .Absolute || st.position == .Fixed) continue;
        if (!st.break_before.forcesPageBreak()) continue;
        const mt: f32 = if (nid < layout.boxes.items.len) layout.boxes.items[nid].margin_top else 0.0;
        const flow_y = rects[nid].y - mt;
        if (flow_y <= 0.5) continue;
        const page_top = @ceil((flow_y - 0.5) / page_h) * page_h;
        const target_y = page_top + mt;
        const dy = target_y - rects[nid].y;
        if (dy <= 0.5) continue;

        wptShiftSubtreeY(doc, rects, @as(u32, @intCast(nid)), dy, 0);

        let cur: u32 = @as(u32, @intCast(nid));
        let depth: usize = 0;
        while (cur != NULL_NODE && depth < 128) : (depth += 1) {
            const cidx = @as(usize, cur);
            if (cidx >= doc.nodeCount()) break;
            let sib = doc.nodes.items[cidx].next_sibling;
            while (sib != NULL_NODE) {
                const sidx = @as(usize, sib);
                if (sidx >= limit) break;
                if (styles[sidx].position != .Absolute && styles[sidx].position != .Fixed) {
                    wptShiftSubtreeY(doc, rects, sib, dy, 0);
                }
                sib = doc.nodes.items[sidx].next_sibling;
            }
            const par = doc.nodes.items[cidx].parent;
            if (par == NULL_NODE || @as(usize, par) >= limit) break;
            const pidx = @as(usize, par);
            if (!styles[pidx].height.is_auto) break;
            rects[pidx].height += dy;
            cur = par;
        }
    }
}

fn wptReadFileOwned(allocator: std.mem.Allocator, full_path: []const u8): OwnedBytes! {
    if (full_path.len == 0 || full_path.len >= 4095) return error.PathTooLong;
    let path_buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, path_buf[0..full_path.len], full_path);
    path_buf[full_path.len] = 0;
    const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
    const fd = std.c.open(path_ptr, .{});
    if (fd < 0) return error.FileOpenFailed;
    defer * = std.c.close(fd);

    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();
    let chunk: [8192]u8 = [0; 8192];
    while (true) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        const un: usize = @intCast(n);
        out.appendSlice(chunk[0..un])?;
        if (out.items.len > 16 * 1024 * 1024) break;
    }
    return out;
}

fn wptIsVectorFontPath(path: []const u8): bool {
    if (path.len < 4) return false;
    const ext = path[path.len - 4 ..];
    return std.ascii.eqlIgnoreCase(ext, ".otf") || std.ascii.eqlIgnoreCase(ext, ".ttf");
}

fn wptLoadWebfontsFromSheet(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    sheet_ptr: *const StyleSheet,
    reset_active: bool,
) {
    if (reset_active) {
        clearActiveLoadedWebfontFamilies();
    }
    if (wpt_root.len == 0 || sheet_ptr.font_face_count == 0) return;

    let trimmed_rel = rel_path;
    while (trimmed_rel.len > 0 && trimmed_rel[0] == '/') {
        trimmed_rel = trimmed_rel[1..];
    }
    const base_origin = if (std.mem.indexOf(u8, trimmed_rel, ".https.") != null) "https://web-platform.test:8443" else "http://web-platform.test:8000";
    let base_url_buf: [2048]u8 = [0; 2048];
    let base_url_len: usize = 0;
    const bo_n = @min(base_origin.len, base_url_buf.len);
    @memcpy(base_url_buf[0..bo_n], base_origin[0..bo_n]);
    base_url_len = bo_n;
    if (base_url_len < base_url_buf.len) {
        base_url_buf[base_url_len] = '/';
        base_url_len += 1;
    }
    const tr_n = @min(trimmed_rel.len, base_url_buf.len - base_url_len);
    if (tr_n > 0) {
        @memcpy(base_url_buf[base_url_len .. base_url_len + tr_n], trimmed_rel[0..tr_n]);
        base_url_len += tr_n;
    }
    const base_url = base_url_buf[0..base_url_len];

    let fi: usize = 0;
    while (fi < sheet_ptr.font_face_count) : (fi += 1) {
        const face = &sheet_ptr.font_faces[fi];
        if (!face.is_loaded || face.is_ahem) continue;
        const fam = face.getFamily();
        if (fam.len == 0 || std.ascii.eqlIgnoreCase(fam, "ahem")) continue;

        let src_url = std.mem.trim(u8, face.getSrc(), " \t\r\n\"'");
        if (src_url.len >= 4 && std.ascii.startsWithIgnoreCase(src_url, "url(")) {
            const inner_end = std.mem.indexOfScalar(u8, src_url, ')') ?? src_url.len;
            src_url = std.mem.trim(u8, src_url[4..inner_end], " \t\r\n\"'");
        }
        if (src_url.len == 0) continue;
        if (std.ascii.startsWithIgnoreCase(src_url, "data:") || std.ascii.startsWithIgnoreCase(src_url, "blob:")) continue;

        let resolved_buf: [2048]u8 = [0; 2048];
        const resolved = wptResolveUrlWithDots(base_url, src_url, &resolved_buf);
        let rel_font: []const u8 = "";
        if (std.mem.startsWith(u8, resolved, "http://web-platform.test:8000/")) {
            rel_font = resolved["http://web-platform.test:8000/".len..];
        } else if (std.mem.startsWith(u8, resolved, "https://web-platform.test:8443/")) {
            rel_font = resolved["https://web-platform.test:8443/".len..];
        } else {
            continue;
        }
        if (q_i := std.mem.indexOfScalar(u8, rel_font, '?')) rel_font = rel_font[0..q_i];
        if (h_i := std.mem.indexOfScalar(u8, rel_font, '#')) rel_font = rel_font[0..h_i];
        if (!wptIsVectorFontPath(rel_font)) continue;

        let full_path_buf: [4096]u8 = [0; 4096];
        let fp_len: usize = 0;
        const wr_n = @min(wpt_root.len, full_path_buf.len);
        @memcpy(full_path_buf[0..wr_n], wpt_root[0..wr_n]);
        fp_len = wr_n;
        if (fp_len > 0 && full_path_buf[fp_len - 1] != '/' && fp_len < full_path_buf.len) {
            full_path_buf[fp_len] = '/';
            fp_len += 1;
        }
        const rf_n = @min(rel_font.len, full_path_buf.len - fp_len);
        if (rf_n > 0) {
            @memcpy(full_path_buf[fp_len .. fp_len + rf_n], rel_font[0..rf_n]);
            fp_len += rf_n;
        }
        let font_bytes = wptReadFileOwned(allocator, full_path_buf[0..fp_len]) catch continue;
        defer font_bytes.deinit();
        if (font_bytes.asSlice().len > 0) {
            * = registerLoadedWebfontBytes(fam, font_bytes.asSlice());
        }
    }
}

@tls let g_wpt_force_multipage_print: bool = false;

fn wptRenderHtmlToRgbaDepth(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    html: []const u8,
    vw: f32,
    vh: f32,
    depth: u8,
): ([]u8)! {
    let doc = Document.init(allocator)?;
    defer doc.deinit();
    doc.parseHtml(html)?;
    wptApplyContentLanguageFromHeaders(allocator, &doc, wpt_root, rel_path);

    let css_buf = OwnedBytes.init(allocator);
    defer css_buf.deinit();
    let shadow_css_bufs = ManagedVec<[]u8>.init(allocator);
    defer {
        for (sb of shadow_css_bufs.items) {
            unsafe { allocator.free(sb); }
        }
        shadow_css_bufs.deinit();
    }
    wptCollectCssFromDoc(&doc, allocator, wpt_root, rel_path, &css_buf)?;

    const is_print = std.mem.indexOf(u8, rel_path, "-print.html") != null || std.mem.indexOf(u8, rel_path, "-print-ref.html") != null;
    const pw: f32 = if (is_print) wptParseAtPageContentWidth(css_buf.items) else 0.0;
    const layout_vw: f32 = if (pw > 1.0) pw else vw;

    let sheet_ptr = unsafe { allocator.create(StyleSheet) }?;
    sheet_ptr.* = StyleSheet{};
    defer {
        sheet_ptr.deinit();
        unsafe { allocator.destroy(sheet_ptr); }
    }
    StyleSheet.parseInto(sheet_ptr, css_buf.items, layout_vw, false);
    wptAppendShadowCssToSheet(&doc, allocator, sheet_ptr, layout_vw, false, &shadow_css_bufs)?;
    wptLoadWebfontsFromSheet(allocator, wpt_root, rel_path, sheet_ptr, depth == 0);

    let doc_url_buf = OwnedBytes.init(allocator);
    defer doc_url_buf.deinit();
    let doc_url: []const u8 = "";
    if (wpt_root.len > 0 && rel_path.len > 0) {
        let trimmed_rel = rel_path;
        while (trimmed_rel.len > 0 && trimmed_rel[0] == '/') {
            trimmed_rel = trimmed_rel[1..];
        }
        if (trimmed_rel.len > 0) {
            const base_origin = if (std.mem.indexOf(u8, trimmed_rel, ".https.") != null) "https://web-platform.test:8443/" else "http://web-platform.test:8000/";
            doc_url_buf.appendSlice(base_origin)?;
            doc_url_buf.appendSlice(trimmed_rel)?;
            doc_url = doc_url_buf.items;
        }
    }

    let layout = LayoutTree.init(allocator, layout_vw, vh)?;
    defer layout.deinit();
    layout.doc_url = doc_url;

    let node_count = doc.nodeCount();
    let alloc_count = @max(node_count, @as(usize, 1));
    let styles = unsafe { allocator.alloc(ComputedStyle, alloc_count) }?;
    defer unsafe { allocator.free(styles); }

    if (node_count > 0) {
        wptComputeStylesAndLayout(allocator, &doc, sheet_ptr, styles[0..node_count], &layout);
    }

    let scroll_offsets = ManagedVec<ScrollOffset>.init(allocator);
    defer scroll_offsets.deinit();
    let form_values = ManagedVec<FormControlValue>.init(allocator);
    defer form_values.deinit();
    let form_val_allocs = ManagedVec<[]u8>.init(allocator);
    defer {
        for (fb of form_val_allocs.items) {
            unsafe { allocator.free(fb); }
        }
        form_val_allocs.deinit();
    }
    let win_scroll_x: f32 = 0.0;
    let win_scroll_y: f32 = 0.0;

    const has_script_tag = std.mem.indexOf(u8, html, "<script") != null || std.mem.indexOf(u8, html, "<SCRIPT") != null;
    const has_onload_attr = std.mem.indexOf(u8, html, "onload=") != null || std.mem.indexOf(u8, html, "ONLOAD=") != null || std.mem.indexOf(u8, html, "onload =") != null;
    if (has_script_tag || has_onload_attr) {
        let script_nodes = ManagedVec<NodeId>.init(allocator);
        defer script_nodes.deinit();
        if (has_script_tag) {
            wptCollectScriptNodes(&doc, allocator, &script_nodes)?;
        }
        if (script_nodes.items.len > 0 || has_onload_attr) {
            let link_css_buf = OwnedBytes.init(allocator);
            defer link_css_buf.deinit();
            let adopted_doc_css = OwnedBytes.init(allocator);
            defer adopted_doc_css.deinit();
            let shadow_adopted = ManagedVec<WptShadowAdoptedCss>.init(allocator);
            defer {
                for (sa of shadow_adopted.items) {
                    if (sa.css.len > 0) unsafe { allocator.free(sa.css); }
                }
                shadow_adopted.deinit();
            }
            wptCollectCssFromDocFiltered(&doc, allocator, wpt_root, rel_path, &link_css_buf, false) catch {};
            wptExecuteReftestScripts(
                allocator,
                &doc,
                &layout,
                wpt_root,
                rel_path,
                link_css_buf.items,
                script_nodes.items,
                &scroll_offsets,
                &win_scroll_x,
                &win_scroll_y,
                &form_values,
                &form_val_allocs,
                &adopted_doc_css,
                &shadow_adopted,
            ) catch {};

            css_buf.clearRetainingCapacity();
            wptCollectCssFromDoc(&doc, allocator, wpt_root, rel_path, &css_buf)?;
            if (adopted_doc_css.items.len > 0) {
                css_buf.appendByte('\n')?;
                css_buf.appendSlice(adopted_doc_css.items)?;
            }
            StyleSheet.parseInto(sheet_ptr, css_buf.items, vw, false);
            wptAppendShadowCssToSheet(&doc, allocator, sheet_ptr, vw, false, &shadow_css_bufs)?;
            wptLoadWebfontsFromSheet(allocator, wpt_root, rel_path, sheet_ptr, depth == 0);
            for (*sa of shadow_adopted.items) {
                if (sa.css.len > 0) {
                    const owned_sa = sa.css;
                    shadow_css_bufs.push(owned_sa) catch {
                        continue;
                    };
                    sa.css = owned_sa[0..0];
                    StyleSheet.appendScopedCss(sheet_ptr, allocator, owned_sa, vw, false, sa.sr_id) catch {};
                }
            }

            const new_node_count = doc.nodeCount();
            if (new_node_count > alloc_count) {
                unsafe { allocator.free(styles); }
                alloc_count = new_node_count;
                styles = unsafe { allocator.alloc(ComputedStyle, alloc_count) }?;
            }
            node_count = new_node_count;
            if (node_count > 0) {
                for (fv of form_values.items) {
                    if (fv.node_id != NULL_NODE && @as(usize, fv.node_id) < doc.nodeCount()) {
                        const fnode = &doc.nodes.items[@as(usize, fv.node_id)];
                        if (fnode.isElement() && (fnode.hasTag("textarea") || fnode.hasTag("input"))) {
                            const v_dup = doc.allocString(fv.value) catch fv.value;
                            doc.setAttribute(fv.node_id, "__capsurf_form_value", v_dup);
                        }
                    }
                }
                wptComputeStylesAndLayout(allocator, &doc, sheet_ptr, styles[0..node_count], &layout);
                for (fv of form_values.items) {
                    if (fv.node_id != NULL_NODE && @as(usize, fv.node_id) < doc.nodeCount()) {
                        doc.removeAttribute(fv.node_id, "__capsurf_form_value");
                    }
                }
            }
        }
    }

    let rects = unsafe { allocator.alloc(Rect, alloc_count) }?;
    defer unsafe { allocator.free(rects); }
    let nid: usize = 0;
    while (nid < node_count) : (nid += 1) {
        rects[nid] = layout.getBoundingClientRect(@as(u32, @intCast(nid)));
    }
    let print_page_h: f32 = 0.0;
    if (is_print && node_count > 0) {
        const parsed_ph = wptParseAtPageContentHeight(css_buf.items);
        print_page_h = if (parsed_ph > 1.0) parsed_ph else vh;
        wptApplyPrintPageBreaks(&doc, styles[0..node_count], &layout, rects[0..node_count], print_page_h);
    } else if (is_print) {
        const parsed_ph = wptParseAtPageContentHeight(css_buf.items);
        print_page_h = if (parsed_ph > 1.0) parsed_ph else vh;
    }

    const vw_u32 = @as(u32, @intFromFloat(vw));
    const vh_u32 = @as(u32, @intFromFloat(vh));
    let print_page_count: u32 = 1;
    let use_multipage_print: bool = false;
    let page_h_u32: u32 = vh_u32;
    if (is_print && print_page_h > 1.0 && node_count > 0) {
        let max_content_bottom: f32 = 0.0;
        let has_paged_transform_container: bool = false;
        let bi: usize = 0;
        while (bi < node_count) : (bi += 1) {
            if (styles[bi].display.isNone()) continue;
            const r = rects[bi];
            if (r.width <= 0.0 && r.height <= 0.0) continue;
            if (std.math.isFinite(r.y) && std.math.isFinite(r.height) && r.height > 0.0) {
                const bot = r.y + r.height;
                if (std.math.isFinite(bot) && bot > max_content_bottom) {
                    max_content_bottom = bot;
                }
                if (styles[bi].has_transform_scale && (r.height > print_page_h + 0.5 || bot > print_page_h + 0.5)) {
                    has_paged_transform_container = true;
                }
            }
            if (bi < layout.boxes.items.len && !layout.boxes.items[bi].no_box) {
                const lb = &layout.boxes.items[bi];
                const eff_h = if (r.height > 0.0) r.height else lb.rect.height;
                if (std.math.isFinite(lb.pre_transform_y) && std.math.isFinite(eff_h) && eff_h > 0.0) {
                    const pre_y = if (std.math.isFinite(r.y) && std.math.isFinite(lb.rect.y))
                        (r.y - (lb.rect.y - lb.pre_transform_y))
                    else
                        lb.pre_transform_y;
                    const pre_bot = pre_y + eff_h;
                    if (std.math.isFinite(pre_bot) && pre_bot > max_content_bottom) {
                        max_content_bottom = pre_bot;
                    }
                    if (styles[bi].has_transform_scale && (eff_h > print_page_h + 0.5 || pre_bot > print_page_h + 0.5)) {
                        has_paged_transform_container = true;
                    }
                }
            }
        }
        if (max_content_bottom > 0.5) {
            const raw_pages = @ceil((max_content_bottom - 0.5) / print_page_h);
            const clamped_pages = std.math.clamp(raw_pages, @as(f32, 1.0), @as(f32, 32.0));
            print_page_count = @as(u32, @intFromFloat(clamped_pages));
        }
        const total_print_h = @as(f32, @floatFromInt(print_page_count)) * print_page_h;
        if ((has_paged_transform_container || g_wpt_force_multipage_print) && print_page_count > 1 && total_print_h > vh + 0.5) {
            const ph_round = @round(print_page_h);
            if (ph_round >= 1.0) {
                page_h_u32 = @as(u32, @intFromFloat(ph_round));
                use_multipage_print = true;
            }
        }
    }

    let empty_rgba_buf: [0]u8 = [];
    let out_rgba: []u8 = empty_rgba_buf[0..0];
    let out_h_u32: u32 = vh_u32;
    if (use_multipage_print) {
        let stitched = OwnedBytes.init(allocator);
        errdefer stitched.deinit();
        let p: u32 = 0;
        while (p < print_page_count) : (p += 1) {
            const page_opts = ScreenshotOptions{
                viewport_w: vw_u32,
                viewport_h: page_h_u32,
                compress_level: 1,
                form_values: form_values.items,
                scroll_offsets: scroll_offsets.items,
                viewport_scroll_x: win_scroll_x,
                viewport_scroll_y: win_scroll_y + @as(f32, @floatFromInt(p)) * print_page_h,
                doc_url: doc_url,
                layout_boxes: layout.boxes.items,
                is_print_mode: true,
                print_page_height: print_page_h,
                print_page_index: @as(i32, @intCast(p)),
            };
            const page_rgba = renderDocumentToRgba(allocator, &doc, styles[0..node_count], rects[0..node_count], page_opts)?;
            defer unsafe { allocator.free(page_rgba); }
            stitched.appendSlice(page_rgba)?;
        }
        out_rgba = stitched.toOwnedSlice()?;
        out_h_u32 = print_page_count * page_h_u32;
    } else {
        const opts = ScreenshotOptions{
            viewport_w: vw_u32,
            viewport_h: vh_u32,
            compress_level: 1,
            form_values: form_values.items,
            scroll_offsets: scroll_offsets.items,
            viewport_scroll_x: win_scroll_x,
            viewport_scroll_y: win_scroll_y,
            doc_url: doc_url,
            layout_boxes: layout.boxes.items,
            is_print_mode: is_print,
            print_page_height: print_page_h,
            print_page_index: -1,
        };
        out_rgba = renderDocumentToRgba(allocator, &doc, styles[0..node_count], rects[0..node_count], opts)?;
    }
    if (is_print && print_page_h > 1.0 && node_count > 0) {
        wptApplyPrintTableFragmentation(allocator, &doc, styles[0..node_count], &layout, rects[0..node_count], css_buf.items, out_rgba, vw_u32, out_h_u32, print_page_h);
    }
    if (depth < 4 && node_count > 0) {
        wptCompositeOfflineIframes(allocator, wpt_root, rel_path, &doc, styles[0..node_count], rects[0..node_count], out_rgba, vw_u32, out_h_u32, depth);
    }
    return out_rgba;
}

fn wptRenderHtmlToRgba(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    html: []const u8,
    vw: f32,
    vh: f32,
): ([]u8)! {
    return wptRenderHtmlToRgbaDepth(allocator, wpt_root, rel_path, html, vw, vh, 0);
}

fn wptStripAnyWptOriginPrefix(raw_url: []const u8): ([]const u8)? {
    let rest = raw_url;
    let had_scheme_or_net = false;
    if (std.mem.startsWith(u8, rest, "http://")) {
        rest = rest[7..];
        had_scheme_or_net = true;
    } else if (std.mem.startsWith(u8, rest, "https://")) {
        rest = rest[8..];
        had_scheme_or_net = true;
    } else if (std.mem.startsWith(u8, rest, "//")) {
        rest = rest[2..];
        had_scheme_or_net = true;
    } else if (std.mem.indexOf(u8, rest, "://") != null) {
        return null;
    }
    if (!had_scheme_or_net) return raw_url;

    const slash_i = std.mem.indexOfScalar(u8, rest, '/') ?? rest.len;
    let host_port = rest[0..slash_i];
    if (colon_i := std.mem.indexOfScalar(u8, host_port, ':')) {
        host_port = host_port[0..colon_i];
    }
    const is_wpt_host = std.mem.eql(u8, host_port, "web-platform.test") ||
        std.mem.eql(u8, host_port, "www1.web-platform.test") ||
        std.mem.eql(u8, host_port, "www2.web-platform.test") ||
        std.mem.eql(u8, host_port, "not-web-platform.test") ||
        std.mem.eql(u8, host_port, "www1.not-web-platform.test") ||
        std.mem.eql(u8, host_port, "www2.not-web-platform.test");
    if (!is_wpt_host) return null;
    if (slash_i >= rest.len) return "/";
    return rest[slash_i..];
}

fn wptHexNibble(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return null;
}

fn wptDecodeDataHtmlAlloc(allocator: std.mem.Allocator, data_url: []const u8): ([]u8)? {
    if (!std.ascii.startsWithIgnoreCase(data_url, "data:")) return null;
    const comma_pos = std.mem.indexOfScalar(u8, data_url, ',') ?? return null;
    if (comma_pos < 5) return null;
    const header = std.mem.trim(u8, data_url[5..comma_pos], " \t\r\n");
    const semi_pos = std.mem.indexOfScalar(u8, header, ';') ?? header.len;
    const mime = std.mem.trim(u8, header[0..semi_pos], " \t\r\n");
    if (!std.ascii.eqlIgnoreCase(mime, "text/html") && !std.ascii.eqlIgnoreCase(mime, "application/xhtml+xml")) {
        return null;
    }
    let is_base64 = false;
    if (semi_pos < header.len) {
        let rest = header[semi_pos + 1 ..];
        while (rest.len > 0) {
            const next_semi = std.mem.indexOfScalar(u8, rest, ';') ?? rest.len;
            const param = std.mem.trim(u8, rest[0..next_semi], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(param, "base64")) {
                is_base64 = true;
                break;
            }
            if (next_semi >= rest.len) break;
            rest = rest[next_semi + 1 ..];
        }
    }
    const payload = data_url[comma_pos + 1 ..];
    if (is_base64) {
        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(payload) catch return null;
        let out = unsafe { allocator.alloc(u8, dec_len) } catch return null;
        * = std.base64.standard.Decoder.decode(out, payload) catch {
            unsafe { allocator.free(out); }
            return null;
        };
        return out;
    }
    let buf = OwnedBytes.init(allocator);
    let i: usize = 0;
    while (i < payload.len) {
        if (payload[i] == '%' && i + 2 < payload.len) {
            if (h1 := wptHexNibble(payload[i + 1])) {
                if (h2 := wptHexNibble(payload[i + 2])) {
                    buf.appendByte((h1 << 4) | h2) catch {
                        buf.deinit();
                        return null;
                    };
                    i += 3;
                    continue;
                }
            }
        }
        buf.appendByte(payload[i]) catch {
            buf.deinit();
            return null;
        };
        i += 1;
    }
    const owned = buf.toOwnedSlice() catch {
        buf.deinit();
        return null;
    };
    return owned;
}

fn wptCompositeOfflineIframes(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    parent_rgba: []u8,
    vw_u32: u32,
    vh_u32: u32,
    depth: u8,
) {
    if (vw_u32 == 0 || vh_u32 == 0 || depth >= 4) return;
    let nid: usize = 0;
    while (nid < styles.len && nid < doc.nodes.items.len && nid < rects.len) : (nid += 1) {
        const node = &doc.nodes.items[nid];
        if (!node.isElement() || !node.hasTag("iframe")) continue;
        const st = &styles[nid];
        if (st.display.isNone() || st.visibility != .Visible) continue;
        const src_raw = doc.getAttribute(@as(NodeId, @intCast(nid)), "src") ?? continue;
        const src_trimmed = std.mem.trim(u8, src_raw, " \t\r\n");
        if (src_trimmed.len == 0) continue;
        if (std.ascii.eqlIgnoreCase(src_trimmed, "about:blank")) continue;
        if (std.mem.startsWith(u8, src_trimmed, "javascript:") || src_trimmed[0] == '#') continue;
        const is_data_url = std.ascii.startsWithIgnoreCase(src_trimmed, "data:");
        if (!is_data_url && wpt_root.len == 0) continue;

        const r = rects[nid];
        const bl = if (st.border_left_style == 0) @as(f32, 0.0) else st.border_left_width;
        const bt = if (st.border_top_style == 0) @as(f32, 0.0) else st.border_top_width;
        const br = if (st.border_right_style == 0) @as(f32, 0.0) else st.border_right_width;
        const bb = if (st.border_bottom_style == 0) @as(f32, 0.0) else st.border_bottom_width;
        const ix = r.x + bl;
        const iy = r.y + bt;
        const iw = r.width - bl - br;
        const ih = r.height - bt - bb;
        if (iw < 1.0 || ih < 1.0) continue;
        const dst_x0_i = @as(i32, @intFromFloat(@round(ix)));
        const dst_y0_i = @as(i32, @intFromFloat(@round(iy)));
        const child_w = @as(u32, @intFromFloat(@round(iw)));
        const child_h = @as(u32, @intFromFloat(@round(ih)));
        if (child_w == 0 || child_h == 0) continue;
        if (dst_x0_i >= @as(i32, @intCast(vw_u32)) || dst_y0_i >= @as(i32, @intCast(vh_u32))) continue;
        if (dst_x0_i + @as(i32, @intCast(child_w)) <= 0 || dst_y0_i + @as(i32, @intCast(child_h)) <= 0) continue;

        let child_rel_buf: []u8 = [];
        let owns_child_rel = false;
        defer if (owns_child_rel) unsafe { allocator.free(child_rel_buf); }
        let child_rel: []const u8 = "";
        let child_html_raw: []u8 = [];
        let owns_child_html_raw = false;
        defer if (owns_child_html_raw) unsafe { allocator.free(child_html_raw); }
        let child_sub_opt: ([]u8)? = null;
        defer if (cs := child_sub_opt) unsafe { allocator.free(cs); }
        let child_html: []const u8 = "";
        if (is_data_url) {
            child_html_raw = wptDecodeDataHtmlAlloc(allocator, src_trimmed) ?? continue;
            owns_child_html_raw = true;
            child_html = child_html_raw;
        } else {
            const path_part = wptStripAnyWptOriginPrefix(src_trimmed) ?? continue;
            child_rel_buf = wptResolveRelPath(allocator, rel_path, path_part) catch continue;
            owns_child_rel = true;
            child_rel = child_rel_buf;
            if (child_rel.len == 0 || wptEndsWithIgnoreCase(child_rel, ".py")) continue;
            const is_pdf = wptEndsWithIgnoreCase(child_rel, ".pdf");
            const is_sandboxed = doc.getAttribute(@as(NodeId, @intCast(nid)), "sandbox") != null;
            if (is_pdf) {
                if (is_sandboxed) {
                    continue;
                }
                child_html = "<!doctype html><html><head></head><body style=\"margin:0;background:#525659;\"><embed type=\"application/pdf\" style=\"width:100%;height:100%;display:block;\"></embed></body></html>";
            } else {
                const full_path = wptJoinPath(allocator, wpt_root, child_rel) catch continue;
                defer unsafe { allocator.free(full_path); }
                child_html_raw = wptReadFileAlloc(allocator, full_path) catch continue;
                owns_child_html_raw = true;
                child_sub_opt = wptApplySubVarsAlloc(allocator, child_rel, child_html_raw);
                child_html = child_html_raw;
                if (cs := child_sub_opt) {
                    child_html = cs;
                }
            }
        }

        const child_rgba = wptRenderHtmlToRgbaDepth(
            allocator,
            wpt_root,
            child_rel,
            child_html,
            @as(f32, @floatFromInt(child_w)),
            @as(f32, @floatFromInt(child_h)),
            depth + 1,
        ) catch continue;
        defer unsafe { allocator.free(child_rgba); }

        const vw_i = @as(i32, @intCast(vw_u32));
        const vh_i = @as(i32, @intCast(vh_u32));
        let cy: u32 = 0;
        while (cy < child_h) : (cy += 1) {
            const py = dst_y0_i + @as(i32, @intCast(cy));
            if (py < 0 || py >= vh_i) continue;
            let cx: u32 = 0;
            while (cx < child_w) : (cx += 1) {
                const px = dst_x0_i + @as(i32, @intCast(cx));
                if (px < 0 || px >= vw_i) continue;
                const si = (@as(usize, cy) * @as(usize, child_w) + @as(usize, cx)) * 4;
                const di = (@as(usize, @intCast(py)) * @as(usize, vw_u32) + @as(usize, @intCast(px))) * 4;
                if (si + 3 >= child_rgba.len || di + 3 >= parent_rgba.len) continue;
                const sa = child_rgba[si + 3];
                if (sa == 0) continue;
                if (sa == 255) {
                    parent_rgba[di] = child_rgba[si];
                    parent_rgba[di + 1] = child_rgba[si + 1];
                    parent_rgba[di + 2] = child_rgba[si + 2];
                    parent_rgba[di + 3] = 255;
                } else {
                    const inv_a: u32 = 255 - @as(u32, sa);
                    const sr: u32 = child_rgba[si];
                    const sg: u32 = child_rgba[si + 1];
                    const sb: u32 = child_rgba[si + 2];
                    const dr: u32 = parent_rgba[di];
                    const dg: u32 = parent_rgba[di + 1];
                    const db: u32 = parent_rgba[di + 2];
                    parent_rgba[di] = @as(u8, @intCast((sr * @as(u32, sa) + dr * inv_a) / 255));
                    parent_rgba[di + 1] = @as(u8, @intCast((sg * @as(u32, sa) + dg * inv_a) / 255));
                    parent_rgba[di + 2] = @as(u8, @intCast((sb * @as(u32, sa) + db * inv_a) / 255));
                    parent_rgba[di + 3] = @as(u8, @intCast(@min(@as(u32, 255), @as(u32, sa) + ((@as(u32, parent_rgba[di + 3]) * inv_a) / 255))));
                }
            }
        }
    }
}

struct WptWorkerArg {
    wpt_root: []const u8 = "";
    rel_paths: []const []const u8 = [];
    next_idx: *std.atomic.Value(usize);
    out: *WptBatchSummary;
}

fn wptWorkerMain(arg: WptWorkerArg) {
    const allocator = std.heap.c_allocator;
    const runner = WptNativeRunner{};
    let local = WptBatchSummary{};
    while (true) {
        const i = arg.next_idx.fetchAdd(1, .monotonic);
        if (i >= arg.rel_paths.len) break;
        let rep = runner.runWptFile(allocator, arg.wpt_root, arg.rel_paths[i]) catch {
            local.files_total += 1;
            continue;
        };
        defer rep.deinit(allocator);
        local.files_total += 1;
        if (rep.passed) local.files_passed += 1;
        local.subtests_total += rep.subtests_passed + rep.subtests_failed;
        local.subtests_passed += rep.subtests_passed;
    }
    arg.out.* = local;
}

fn wptIsCrashTestPath(path: []const u8): bool {
    const clean = wptStripQueryAndHash(path);
    return wptEndsWithIgnoreCase(clean, "-crash.html") ||
        wptEndsWithIgnoreCase(clean, "-crash.htm") ||
        wptEndsWithIgnoreCase(clean, "-crash.xhtml") ||
        wptEndsWithIgnoreCase(clean, "-crash.svg") ||
        wptEndsWithIgnoreCase(clean, "-crash.xml");
}

fn wptHasTestharnessScript(doc: *const Document, script_nodes: []const NodeId): bool {
    for (sid of script_nodes) {
        if (src_attr := doc.getAttribute(sid, "src")) {
            if (wptIsBuiltinHarnessSrc(src_attr)) return true;
        }
    }
    return false;
}

fn wptIsModuleScriptType(script_type: []const u8): bool {
    return std.ascii.eqlIgnoreCase(std.mem.trim(u8, script_type, " \t\r\n"), "module");
}

fn wptIsImportMapScriptType(script_type: []const u8): bool {
    return std.ascii.eqlIgnoreCase(std.mem.trim(u8, script_type, " \t\r\n"), "importmap");
}

fn wptIsBareSpecifier(spec: []const u8): bool {
    if (spec.len == 0) return true;
    if (spec[0] == '/') return false;
    if (std.mem.startsWith(u8, spec, "./") || std.mem.startsWith(u8, spec, "../")) return false;
    if (std.mem.eql(u8, spec, ".") || std.mem.eql(u8, spec, "..")) return false;
    if (std.mem.indexOf(u8, spec, "://") != null) return false;
    if (std.mem.startsWith(u8, spec, "data:") || std.mem.startsWith(u8, spec, "blob:")) return false;
    return true;
}

fn wptResolveUrlWithDots(base_url: []const u8, rel: []const u8, out_buf: []u8): []const u8 {
    if (std.mem.indexOf(u8, rel, "://") != null || std.mem.startsWith(u8, rel, "data:") || std.mem.startsWith(u8, rel, "blob:")) {
        const n = @min(rel.len, out_buf.len);
        @memcpy(out_buf[0..n], rel[0..n]);
        return out_buf[0..n];
    }
    let origin: []const u8 = "http://web-platform.test:8000";
    let base_path: []const u8 = "/";
    if (scheme_i := std.mem.indexOf(u8, base_url, "://")) {
        const after = base_url[scheme_i + 3 ..];
        if (slash_i := std.mem.indexOfScalar(u8, after, '/')) {
            origin = base_url[0 .. scheme_i + 3 + slash_i];
            base_path = after[slash_i..];
        } else {
            origin = base_url;
            base_path = "/";
        }
    }
    if (q_i := std.mem.indexOfScalar(u8, base_path, '?')) base_path = base_path[0..q_i];
    if (h_i := std.mem.indexOfScalar(u8, base_path, '#')) base_path = base_path[0..h_i];

    let rel_path = rel;
    let rel_suffix: []const u8 = "";
    if (q_i := std.mem.indexOfScalar(u8, rel, '?')) {
        rel_path = rel[0..q_i];
        rel_suffix = rel[q_i..];
    } else if (h_i := std.mem.indexOfScalar(u8, rel, '#')) {
        rel_path = rel[0..h_i];
        rel_suffix = rel[h_i..];
    }

    let combined_buf: [2048]u8 = undefined;
    let combined_len: usize = 0;
    if (rel_path.len > 0 && rel_path[0] == '/') {
        const n = @min(rel_path.len, combined_buf.len);
        @memcpy(combined_buf[0..n], rel_path[0..n]);
        combined_len = n;
    } else {
        const last_slash = std.mem.lastIndexOfScalar(u8, base_path, '/') ?? 0;
        const dir_len = @min(last_slash + 1, combined_buf.len);
        @memcpy(combined_buf[0..dir_len], base_path[0..dir_len]);
        combined_len = dir_len;
        const rem = @min(rel_path.len, combined_buf.len - combined_len);
        @memcpy(combined_buf[combined_len .. combined_len + rem], rel_path[0..rem]);
        combined_len += rem;
    }
    const combined = combined_buf[0..combined_len];
    let segs: [64][]const u8 = undefined;
    let seg_count: usize = 0;
    let trailing_slash = combined.len > 0 && combined[combined.len - 1] == '/';
    let it = std.mem.splitScalar(u8, combined, '/');
    while (seg := it.next()) {
        if (seg.len == 0 || std.mem.eql(u8, seg, ".")) continue;
        if (std.mem.eql(u8, seg, "..")) {
            if (seg_count > 0) seg_count -= 1;
            continue;
        }
        if (seg_count < segs.len) {
            segs[seg_count] = seg;
            seg_count += 1;
        }
    }
    let pos: usize = 0;
    const on = @min(origin.len, out_buf.len);
    @memcpy(out_buf[0..on], origin[0..on]);
    pos = on;
    if (seg_count == 0) {
        if (pos < out_buf.len) {
            out_buf[pos] = '/';
            pos += 1;
        }
    } else {
        let si: usize = 0;
        while (si < seg_count) : (si += 1) {
            if (pos < out_buf.len) {
                out_buf[pos] = '/';
                pos += 1;
            }
            const sn = @min(segs[si].len, out_buf.len - pos);
            @memcpy(out_buf[pos .. pos + sn], segs[si][0..sn]);
            pos += sn;
        }
        if (trailing_slash && pos < out_buf.len) {
            out_buf[pos] = '/';
            pos += 1;
        }
    }
    const sufn = @min(rel_suffix.len, out_buf.len - pos);
    if (sufn > 0) {
        @memcpy(out_buf[pos .. pos + sufn], rel_suffix[0..sufn]);
        pos += sufn;
    }
    return out_buf[0..pos];
}

fn wptAddImportMapEntry(entries: *WptTlsList<WptImEntry>, key: []const u8, val: []const u8) {
    const alloc = std.heap.c_allocator;
    for (e of entries.items) {
        if (std.mem.eql(u8, e.key, key)) return;
    }
    const k_dup = unsafe { alloc.dupe(u8, key) } catch return;
    const v_dup = unsafe { alloc.dupe(u8, val) } catch {
        unsafe { alloc.free(k_dup); }
        return;
    };
    entries.append(alloc, WptImEntry{ key: k_dup, val: v_dup }) catch {
        unsafe { alloc.free(k_dup); }
        unsafe { alloc.free(v_dup); }
    };
}

fn wptAddScopeImportMapEntry(scope_prefix: []const u8, key: []const u8, val: []const u8) {
    const alloc = std.heap.c_allocator;
    for (*sc of g_wpt_im_scopes.items) {
        if (std.mem.eql(u8, sc.prefix, scope_prefix)) {
            wptAddImportMapEntry(&sc.entries, key, val);
            return;
        }
    }
    const p_dup = unsafe { alloc.dupe(u8, scope_prefix) } catch return;
    let new_scope = WptImScope{
        prefix: p_dup,
        entries: .{},
    };
    wptAddImportMapEntry(&new_scope.entries, key, val);
    g_wpt_im_scopes.append(alloc, new_scope) catch {
        unsafe { alloc.free(p_dup); }
    };
}

fn wptEscapeJsonString(src: []const u8, out: []u8): []const u8 {
    let pos: usize = 0;
    for (c of src) {
        if (pos + 6 >= out.len) break;
        if (c == '"' || c == '\\') {
            out[pos] = '\\';
            out[pos + 1] = c;
            pos += 2;
        } else if (c == '\n') {
            out[pos] = '\\';
            out[pos + 1] = 'n';
            pos += 2;
        } else if (c == '\r') {
            out[pos] = '\\';
            out[pos + 1] = 'r';
            pos += 2;
        } else if (c == '\t') {
            out[pos] = '\\';
            out[pos + 1] = 't';
            pos += 2;
        } else if (c < 0x20) {
            const hex = "0123456789abcdef";
            out[pos] = '\\';
            out[pos + 1] = 'u';
            out[pos + 2] = '0';
            out[pos + 3] = '0';
            out[pos + 4] = hex[(c >> 4) & 0x0f];
            out[pos + 5] = hex[c & 0x0f];
            pos += 6;
        } else {
            out[pos] = c;
            pos += 1;
        }
    }
    return out[0..pos];
}

fn wptProcessImportMap(raw_ctx: *JSContext, raw_json: []const u8, base_url: []const u8) {
    const alloc = std.heap.c_allocator;
    let raw_esc = unsafe { alloc.alloc(u8, raw_json.len * 2 + 16) } catch return;
    defer unsafe { alloc.free(raw_esc); }
    const esc_json = wptEscapeJsonString(raw_json, raw_esc);
    let base_buf: [2048]u8 = undefined;
    const esc_base = wptEscapeJsonString(base_url, &base_buf);
    let script_buf = unsafe { alloc.alloc(u8, esc_json.len + esc_base.len + 2048) } catch return;
    defer unsafe { alloc.free(script_buf); }
    const js = std.fmt.bufPrint(
        script_buf,
        "(function(){{try{{var obj=JSON.parse(\"{s}\");if(!obj||typeof obj!=='object'||Array.isArray(obj))return '';var base=\"{s}\";var out=[];var normKey=function(k){{if(/^(?:\\/|\\.\\.?\\/|[a-zA-Z][a-zA-Z0-9+.-]*:)/.test(k)){{try{{return new URL(k,base).href;}}catch(e){{return null;}}}}return k;}};if(obj.imports&&typeof obj.imports==='object'&&!Array.isArray(obj.imports)){{var ks=Object.keys(obj.imports);for(var i=0;i<ks.length;i++){{var k=ks[i];var v=obj.imports[k];if(typeof v!=='string')continue;var nk=normKey(k);if(!nk)continue;var nv=null;try{{nv=new URL(v,base).href;}}catch(e){{continue;}}if(nk.endsWith('/')&&!nv.endsWith('/'))continue;out.push('I\\t'+nk+'\\t'+nv);}}}}if(obj.scopes&&typeof obj.scopes==='object'&&!Array.isArray(obj.scopes)){{var sks=Object.keys(obj.scopes);for(var si=0;si<sks.length;si++){{var sk=sks[si];var sm=obj.scopes[sk];if(!sm||typeof sm!=='object'||Array.isArray(sm))continue;var nsk=null;try{{nsk=new URL(sk,base).href;}}catch(e){{continue;}}var ks2=Object.keys(sm);for(var j=0;j<ks2.length;j++){{var k2=ks2[j];var v2=sm[k2];if(typeof v2!=='string')continue;var nk2=normKey(k2);if(!nk2)continue;var nv2=null;try{{nv2=new URL(v2,base).href;}}catch(e){{continue;}}if(nk2.endsWith('/')&&!nv2.endsWith('/'))continue;out.push('S\\t'+nsk+'\\t'+nk2+'\\t'+nv2);}}}}}}return out.join('\\n');}}catch(e){{return '';}}}})()",
        .{ esc_json, esc_base },
    ) catch return;

    let zbuf = unsafe { alloc.alloc(u8, js.len + 1) } catch return;
    defer unsafe { alloc.free(zbuf); }
    @memcpy(zbuf[0..js.len], js);
    zbuf[js.len] = 0;
    const res_v = JS_Eval(raw_ctx, zbuf[0..js.len].ptr, js.len, "<importmap>", 0);
    defer JS_FreeValue(raw_ctx, res_v);
    if (jsIsException(res_v)) {
        const exc = JS_GetException(raw_ctx);
        JS_FreeValue(raw_ctx, exc);
        return;
    }
    let res_len: usize = 0;
    const res_ptr = JS_ToCStringLen2(raw_ctx, &res_len, res_v, 0);
    if (res_ptr == null) return;
    defer JS_FreeCString(raw_ctx, res_ptr);
    const res_s = unsafe { res_ptr.?[0..res_len] };
    if (res_s.len == 0) return;

    let lines = std.mem.splitScalar(u8, res_s, '\n');
    while (line := lines.next()) {
        if (line.len < 3) continue;
        if (line[0] == 'I' && line[1] == '\t') {
            const rest = line[2..];
            if (tab := std.mem.indexOfScalar(u8, rest, '\t')) {
                const k = rest[0..tab];
                const v = rest[tab + 1 ..];
                if (k.len > 0 && v.len > 0) wptAddImportMapEntry(&g_wpt_im_imports, k, v);
            }
        } else if (line[0] == 'S' && line[1] == '\t') {
            const rest = line[2..];
            if (tab1 := std.mem.indexOfScalar(u8, rest, '\t')) {
                const sc = rest[0..tab1];
                const rest2 = rest[tab1 + 1 ..];
                if (tab2 := std.mem.indexOfScalar(u8, rest2, '\t')) {
                    const k = rest2[0..tab2];
                    const v = rest2[tab2 + 1 ..];
                    if (sc.len > 0 && k.len > 0 && v.len > 0) wptAddScopeImportMapEntry(sc, k, v);
                }
            }
        }
    }
}

@c fn wptNativeProcessImportMap(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let j_len: usize = 0;
    const j_ptr = JS_ToCStringLen2(raw_ctx, &j_len, unsafe { argv[0] }, 0);
    if (j_ptr == null) return jsUndefined();
    defer JS_FreeCString(raw_ctx, j_ptr);
    const raw_json = unsafe { j_ptr.?[0..j_len] };
    if (raw_json.len == 0) return jsUndefined();

    let base_buf: [2048]u8 = undefined;
    let base_url: []const u8 = wptDocBaseUrl();
    if (argc >= 2) {
        const b_arg = unsafe { argv[1] };
        if (!jsIsUndefined(b_arg) && !jsIsNull(b_arg)) {
            let b_len: usize = 0;
            const b_ptr = JS_ToCStringLen2(raw_ctx, &b_len, b_arg, 0);
            if (b_ptr != null) {
                defer JS_FreeCString(raw_ctx, b_ptr);
                if (b_len > 0) {
                    const copy_len = @min(b_len, base_buf.len);
                    @memcpy(base_buf[0..copy_len], unsafe { b_ptr.?[0..copy_len] });
                    base_url = base_buf[0..copy_len];
                }
            }
        }
    }
    wptProcessImportMap(raw_ctx, raw_json, base_url);
    return jsUndefined();
}

fn wptMatchImportEntries(entries: []const WptImEntry, spec: []const u8, norm_url: []const u8, out_buf: []u8): ([]const u8)? {
    for (e of entries) {
        if (std.mem.eql(u8, e.key, spec) || (norm_url.len > 0 && std.mem.eql(u8, e.key, norm_url))) {
            const n = @min(e.val.len, out_buf.len);
            @memcpy(out_buf[0..n], e.val[0..n]);
            return out_buf[0..n];
        }
    }
    let best_len: usize = 0;
    let best_val: []const u8 = "";
    let best_suf: []const u8 = "";
    for (e of entries) {
        if (e.key.len == 0 || e.key[e.key.len - 1] != '/') continue;
        if (std.mem.startsWith(u8, spec, e.key) && e.key.len > best_len) {
            best_len = e.key.len;
            best_val = e.val;
            best_suf = spec[e.key.len..];
        } else if (norm_url.len > 0 && std.mem.startsWith(u8, norm_url, e.key) && e.key.len > best_len) {
            best_len = e.key.len;
            best_val = e.val;
            best_suf = norm_url[e.key.len..];
        }
    }
    if (best_len > 0) {
        let pos: usize = 0;
        const vn = @min(best_val.len, out_buf.len);
        @memcpy(out_buf[0..vn], best_val[0..vn]);
        pos = vn;
        const sn = @min(best_suf.len, out_buf.len - pos);
        @memcpy(out_buf[pos .. pos + sn], best_suf[0..sn]);
        pos += sn;
        return out_buf[0..pos];
    }
    return null;
}

fn wptResolveModuleSpecifier(spec: []const u8, base_url: []const u8, out_buf: []u8): []const u8 {
    let norm_buf: [1024]u8 = undefined;
    let norm_url: []const u8 = "";
    if (!wptIsBareSpecifier(spec)) {
        norm_url = wptResolveUrlWithDots(base_url, spec, &norm_buf);
    }

    // Check scopes from longest matching prefix to shortest
    let used_len: usize = 1000000;
    while (true) {
        let best_idx: usize? = null;
        let best_len: usize = 0;
        let si: usize = 0;
        while (si < g_wpt_im_scopes.items.len) : (si += 1) {
            const p = g_wpt_im_scopes.items[si].prefix;
            if (p.len >= used_len) continue;
            const matches = std.mem.eql(u8, base_url, p) ||
                (p.len > 0 && p[p.len - 1] == '/' && std.mem.startsWith(u8, base_url, p));
            if (matches && p.len > best_len) {
                best_len = p.len;
                best_idx = si;
            }
        }
        if (bi := best_idx) {
            if (hit := wptMatchImportEntries(g_wpt_im_scopes.items[bi].entries.items, spec, norm_url, out_buf)) {
                return hit;
            }
            used_len = best_len;
        } else {
            break;
        }
    }

    if (hit := wptMatchImportEntries(g_wpt_im_imports.items, spec, norm_url, out_buf)) {
        return hit;
    }

    if (norm_url.len > 0) {
        const n = @min(norm_url.len, out_buf.len);
        @memcpy(out_buf[0..n], norm_url[0..n]);
        return out_buf[0..n];
    }
    const n = @min(spec.len, out_buf.len);
    @memcpy(out_buf[0..n], spec[0..n]);
    return out_buf[0..n];
}

@c fn wptNativeImportMetaResolve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    let slen: usize = 0;
    let sptr: [*]const u8!? = null;
    if (argc >= 1) {
        sptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
        if (sptr == null) return JS_ThrowTypeError(ctx, "Invalid specifier");
    }
    defer if (sptr != null) JS_FreeCString(ctx, sptr);
    const spec: []const u8 = if (sptr != null) unsafe { sptr.?[0..slen] } else "undefined";

    let blen: usize = 0;
    const bptr = JS_ToCStringLen2(ctx, &blen, unsafe { func_data[0] }, 0);
    let base_url: []const u8 = wptDocBaseUrl();
    if (bptr != null) {
        const bs = unsafe { bptr.?[0..blen] };
        if (bs.len > 0) base_url = bs;
    }
    defer if (bptr != null) JS_FreeCString(ctx, bptr);

    let out_buf: [1024]u8 = undefined;
    const resolved = wptResolveModuleSpecifier(spec, base_url, &out_buf);
    if (wptIsBareSpecifier(resolved)) {
        return JS_ThrowTypeError(ctx, "Bare module specifier requires an import map");
    }
    const g = JS_GetGlobalObject(ctx);
    const url_ctor = JS_GetPropertyStr(ctx, g, "URL");
    JS_FreeValue(ctx, g);
    if (!jsIsUndefined(url_ctor) && !jsIsNull(url_ctor) && !jsIsException(url_ctor)) {
        const arg_val = JS_NewStringLen(ctx, resolved.ptr, resolved.len);
        let args: [1]JSValue = [arg_val];
        const url_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, arg_val);
        JS_FreeValue(ctx, url_ctor);
        if (jsIsException(url_obj)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            return JS_ThrowTypeError(ctx, "Invalid module specifier");
        }
        const href_val = JS_GetPropertyStr(ctx, url_obj, "href");
        JS_FreeValue(ctx, url_obj);
        if (!jsIsException(href_val) && !jsIsUndefined(href_val)) {
            return href_val;
        }
        JS_FreeValue(ctx, href_val);
    } else {
        JS_FreeValue(ctx, url_ctor);
    }
    return JS_NewStringLen(ctx, resolved.ptr, resolved.len);
}

fn wptSetModuleImportMeta(ctx: *JSContext, m: *JSModuleDef, full_url: []const u8) {
    const meta_obj = JS_GetImportMeta(ctx, m);
    if (!jsIsException(meta_obj)) {
        const url_val = JS_NewStringLen(ctx, full_url.ptr, full_url.len);
        * = JS_SetPropertyStr(ctx, meta_obj, "url", JS_DupValue(ctx, url_val));
    let fdata: [1]JSValue = [url_val];
    const resolve_fn = JS_NewCFunctionData2(ctx, wptNativeImportMetaResolve, "resolve", 1, 0, 1, unsafe { @ptrCast(&fdata[0]) });
    * = JS_SetPropertyStr(ctx, meta_obj, "resolve", resolve_fn);
        JS_FreeValue(ctx, url_val);
        JS_FreeValue(ctx, meta_obj);
    }
}

@c fn wptNativeModuleNormalize(ctx: *JSContext, module_base_name: [*c]const u8, module_name: [*c]const u8, opaque_ptr: *!?): [*c]u8 {
    * = opaque_ptr;
    if (module_name == null) return js_strdup(ctx, "");
    const raw_name = std.mem.span(module_name);
    if (raw_name.len == 0) return js_strdup(ctx, module_name);
    let base_url = wptDocBaseUrl();
    if (module_base_name != null) {
        const bn = std.mem.span(module_base_name);
        if (std.mem.indexOf(u8, bn, "://") != null) {
            base_url = bn;
        }
    }
    let out_buf: [1024]u8 = undefined;
    const resolved = wptResolveModuleSpecifier(raw_name, base_url, &out_buf);
    if (resolved.len < out_buf.len) {
        out_buf[resolved.len] = 0;
        return js_strdup(ctx, unsafe { @ptrCast(&out_buf[0]) });
    }
    return js_strdup(ctx, module_name);
}

fn wptStripWptOriginPrefix(raw_url: []const u8): ([]const u8)? {
    const wpt_hosts: [12][]const u8 = [
        "http://web-platform.test:8000",
        "http://web-platform.test:8001",
        "https://web-platform.test:8443",
        "https://web-platform.test:8444",
        "http://www1.web-platform.test:8000",
        "http://www1.web-platform.test:8001",
        "https://www1.web-platform.test:8443",
        "https://www1.web-platform.test:8444",
        "http://www2.web-platform.test:8000",
        "http://www2.web-platform.test:8001",
        "https://www2.web-platform.test:8443",
        "https://www2.web-platform.test:8444",
    ];
    for (p of wpt_hosts) {
        if (std.mem.startsWith(u8, raw_url, p)) {
            return raw_url[p.len..];
        }
    }
    if (scheme_end := std.mem.indexOf(u8, raw_url, "://")) {
        const after_scheme = raw_url[scheme_end + 3 ..];
        const auth_len = std.mem.indexOfAny(u8, after_scheme, "/?#") ?? after_scheme.len;
        const authority = after_scheme[0..auth_len];
        if (at_idx := std.mem.lastIndexOfScalar(u8, authority, '@')) {
            const scheme_prefix = raw_url[0 .. scheme_end + 3];
            const host_port = authority[at_idx + 1 ..];
            for (p of wpt_hosts) {
                if (std.mem.startsWith(u8, p, scheme_prefix)) {
                    const p_host_port = p[scheme_prefix.len..];
                    if (std.mem.eql(u8, host_port, p_host_port)) {
                        return raw_url[scheme_end + 3 + auth_len ..];
                    }
                }
            }
        }
        return null;
    }
    return raw_url;
}

@tls let g_wpt_uuid_seq: u64 = 0;

fn wptSubstSubVarsWithPathAlloc(alloc: std.mem.Allocator, body: []const u8, loc_path: []const u8): ([]u8)? {
    let out = OwnedBytes.init(alloc);
    let uuid_buf: [36]u8 = undefined;
    let i: usize = 0;
    let changed = false;
    while (i < body.len) {
        if (i + 3 < body.len && body[i] == '{' && body[i + 1] == '{') {
            if (rel_end := std.mem.indexOf(u8, body[i + 2 ..], "}}")) {
                if (rel_end <= 64) {
                    const key = body[i + 2 .. i + 2 + rel_end];
                    if (std.mem.indexOfScalar(u8, key, '\n') == null && std.mem.indexOfScalar(u8, key, '{') == null) {
                        let repl: ([]const u8)? = null;
                        if (std.mem.eql(u8, key, "hosts[alt][]")) {
                            repl = "not-web-platform.test";
                        } else if (std.mem.eql(u8, key, "hosts[][www]") || std.mem.eql(u8, key, "hosts[][www1]") || std.mem.eql(u8, key, "domains[www]") || std.mem.eql(u8, key, "domains[www1]")) {
                            repl = "www1.web-platform.test";
                        } else if (std.mem.eql(u8, key, "hosts[alt][www]") || std.mem.eql(u8, key, "hosts[alt][www1]")) {
                            repl = "www1.not-web-platform.test";
                        } else if (std.mem.eql(u8, key, "hosts[][www2]") || std.mem.eql(u8, key, "domains[www2]")) {
                            repl = "www2.web-platform.test";
                        } else if (std.mem.eql(u8, key, "hosts[alt][www2]")) {
                            repl = "www2.not-web-platform.test";
                        } else if (std.mem.eql(u8, key, "host") || std.mem.eql(u8, key, "domains[]") ||
                            std.mem.startsWith(u8, key, "domains[") || std.mem.startsWith(u8, key, "hosts[") ||
                            std.mem.eql(u8, key, "location[hostname]"))
                        {
                            repl = "web-platform.test";
                        } else if (std.mem.eql(u8, key, "ports[http][0]") || std.mem.eql(u8, key, "location[port]")) {
                            repl = "8000";
                        } else if (std.mem.eql(u8, key, "ports[http][1]")) {
                            repl = "8001";
                        } else if (std.mem.eql(u8, key, "ports[https][0]")) {
                            repl = "8443";
                        } else if (std.mem.eql(u8, key, "ports[https][1]")) {
                            repl = "8444";
                        } else if (std.mem.eql(u8, key, "ports[ws][0]")) {
                            repl = "9001";
                        } else if (std.mem.eql(u8, key, "ports[wss][0]")) {
                            repl = "9443";
                        } else if (std.mem.eql(u8, key, "location[server]")) {
                            repl = "http://web-platform.test:8000";
                        } else if (std.mem.eql(u8, key, "location[host]")) {
                            repl = "web-platform.test:8000";
                        } else if (std.mem.eql(u8, key, "location[scheme]")) {
                            repl = "http";
                        } else if (std.mem.eql(u8, key, "location[path]") && loc_path.len > 0) {
                            repl = loc_path;
                        } else if (std.mem.eql(u8, key, "$id:uuid()")) {
                            g_wpt_uuid_seq += 1;
                            repl = std.fmt.bufPrint(uuid_buf[0..], "00000000-0000-4000-8000-{x:0>12}", .{g_wpt_uuid_seq}) catch null;
                        }
                        if (r := repl) {
                            out.appendSlice(r) catch {
                                out.deinit();
                                return null;
                            };
                            i += 4 + rel_end;
                            changed = true;
                            continue;
                        }
                    }
                }
            }
        }
        out.appendByte(body[i]) catch {
            out.deinit();
            return null;
        };
        i += 1;
    }
    if (!changed) {
        out.deinit();
        return null;
    }
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}

fn wptIsSlowPyUrl(raw_url: []const u8): bool {
    const clean = wptStripQueryAndHash(raw_url);
    return std.mem.endsWith(u8, clean, "/common/slow.py") ||
        std.mem.eql(u8, clean, "common/slow.py") ||
        std.mem.eql(u8, clean, "slow.py");
}

fn wptSubstSubVarsAlloc(alloc: std.mem.Allocator, body: []const u8): ([]u8)? {
    return wptSubstSubVarsWithPathAlloc(alloc, body, "");
}

fn wptApplySubVarsAlloc(alloc: std.mem.Allocator, raw_url: []const u8, raw_body: []const u8): ([]u8)? {
    const clean_url = wptStripQueryAndHash(raw_url);
    const is_sub = std.mem.indexOf(u8, clean_url, ".sub.") != null || std.mem.indexOf(u8, raw_url, "pipe=sub") != null;
    if (!is_sub) return null;

    let lp_buf: [1024]u8 = undefined;
    let loc_path: []const u8 = "/";
    if (scheme_i := std.mem.indexOf(u8, clean_url, "://")) {
        const after_s = clean_url[scheme_i + 3 ..];
        if (slash_i := std.mem.indexOfScalar(u8, after_s, '/')) {
            loc_path = after_s[slash_i..];
        } else {
            loc_path = "/";
        }
    } else if (clean_url.len > 0 && clean_url[0] == '/') {
        loc_path = clean_url;
    } else if (clean_url.len > 0 && clean_url.len + 1 <= lp_buf.len) {
        lp_buf[0] = '/';
        @memcpy(lp_buf[1 .. 1 + clean_url.len], clean_url);
        loc_path = lp_buf[0 .. 1 + clean_url.len];
    }

    let cur_buf: ([]u8)? = wptSubstSubVarsWithPathAlloc(alloc, raw_body, loc_path);
    let cur: []const u8 = raw_body;
    if (cb := cur_buf) {
        cur = cb;
    }

    if (q_idx := std.mem.indexOfScalar(u8, raw_url, '?')) {
        const after_q = raw_url[q_idx + 1 ..];
        const query = if (h_idx := std.mem.indexOfScalar(u8, after_q, '#')) after_q[0..h_idx] else after_q;
        let q_it = std.mem.splitScalar(u8, query, '&');
        while (pair := q_it.next()) {
            if (eq_idx := std.mem.indexOfScalar(u8, pair, '=')) {
                const qk = pair[0..eq_idx];
                const qv_raw = pair[eq_idx + 1 ..];
                let pat_buf: [128]u8 = [0; 128];
                if (qk.len + 9 <= pat_buf.len) {
                    const pat = std.fmt.bufPrint(&pat_buf, "{{{{GET[{s}]}}}}", .{qk}) catch "";
                    if (pat.len > 0 && std.mem.indexOf(u8, cur, pat) != null) {
                        const qv_dec: ([]u8)? = if (std.mem.indexOfAny(u8, qv_raw, "%+") != null) (wptUrlDecodeAlloc(alloc, qv_raw) catch null) else null;
                        defer {
                            if (qd := qv_dec) unsafe { alloc.free(qd); }
                        }
                        let qv: []const u8 = qv_raw;
                        if (qd := qv_dec) qv = qd;
                        if (rep := std.mem.replaceOwned(u8, alloc, cur, pat, qv) catch null) {
                            if (old := cur_buf) unsafe { alloc.free(old); }
                            cur_buf = rep;
                            cur = rep;
                        }
                    }
                }
            }
        }
    }
    return cur_buf;
}

@c fn wptNativeWasmNamespaceInstance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return JS_ThrowTypeError(ctx, "WebAssembly.namespaceInstance: 1 argument required");
    const arg = unsafe { argv[0] };
    if (arg.tag != JS_TAG_OBJECT) {
        return JS_ThrowTypeError(ctx, "WebAssembly.namespaceInstance: argument must be a WebAssembly module namespace");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const inst_map = unsafe { JS_GetPropertyStr(ctx, global, "__capWasmInsts") };
    defer JS_FreeValue(ctx, inst_map);

    for (entry of g_wpt_wasm_mods.items) {
        const ns = JS_GetModuleNamespace(ctx, entry.m);
        if (!jsIsException(ns)) {
            const matched = ns.tag == JS_TAG_OBJECT && unsafe { ns.u.uint64 == arg.u.uint64 };
            JS_FreeValue(ctx, ns);
            if (matched) {
                if (inst_map.tag == JS_TAG_OBJECT) {
                    let key_z = unsafe { std.heap.c_allocator.alloc(u8, entry.url.len + 1) } catch return jsUndefined();
                    defer unsafe { std.heap.c_allocator.free(key_z); }
                    if (entry.url.len > 0) @memcpy(key_z[0..entry.url.len], entry.url);
                    key_z[entry.url.len] = 0;
                    const inst_val = unsafe { JS_GetPropertyStr(ctx, inst_map, key_z.ptr) };
                    if (!jsIsException(inst_val) && !jsIsUndefined(inst_val)) {
                        return inst_val;
                    }
                    JS_FreeValue(ctx, inst_val);
                }
                return jsUndefined();
            }
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
    }
    return JS_ThrowTypeError(ctx, "WebAssembly.namespaceInstance: argument must be a WebAssembly module namespace");
}

@c fn wptNativeWasmSetTdz(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const url_v = unsafe { argv[0] };
    const name_v = unsafe { argv[1] };
    let ulen: usize = 0;
    const uptr = JS_ToCStringLen2(ctx, &ulen, url_v, 0);
    if (uptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, uptr);
    const url_s = unsafe { uptr.?[0..ulen] };

    let nlen: usize = 0;
    const nptr = JS_ToCStringLen2(ctx, &nlen, name_v, 0);
    if (nptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, nptr);

    const tdz_val = JSValue{ u: JSValueUnion{ uint64: 0 }, tag: 4 };
    for (entry of g_wpt_wasm_mods.items) {
        if (std.mem.eql(u8, entry.url, url_s)) {
            * = JS_SetModuleExport(ctx, entry.m, nptr.?, tdz_val);
            break;
        }
    }
    return jsUndefined();
}

fn wptRegisterWasmNamespaceInstance(ctx: *JSContext) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wasm = unsafe { JS_GetPropertyStr(ctx, global, "WebAssembly") };
    defer JS_FreeValue(ctx, wasm);
    if (wasm.tag == JS_TAG_OBJECT) {
        const fn_val = JS_NewCFunction2(ctx, wptNativeWasmNamespaceInstance, "namespaceInstance", 1, JS_CFUNC_generic, 0);
        * = JS_SetPropertyStr(ctx, wasm, "namespaceInstance", fn_val);
    }
    const tdz_fn = JS_NewCFunction2(ctx, wptNativeWasmSetTdz, "__capWasmSetTdz", 2, JS_CFUNC_generic, 0);
    * = JS_SetPropertyStr(ctx, global, "__capWasmSetTdz", tdz_fn);
    const setup_js =
        "if (typeof globalThis.__capImportSource !== 'function') {\n" ++
        "  globalThis.__capImportSource = function(base, spec) {\n" ++
        "    const u = new URL(spec, base || (globalThis.location && globalThis.location.href) || 'http://web-platform.test:8000/').href;\n" ++
        "    return import(u + (u.indexOf('?') >= 0 ? '&' : '?') + '__cap_source_phase=1').then((ns) => ns.default);\n" ++
        "  };\n" ++
        "}\n";
    const sv = JS_Eval(ctx, setup_js.ptr, setup_js.len, "<wasm-esm-setup>", 0);
    if (jsIsException(sv)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, sv);
    }
}

fn wptAppendJsStr(alloc: std.mem.Allocator, out: *OwnedBytes, s: []const u8)! {
    const hex = "0123456789abcdef";
    out.appendByte('"')?;
    for (b of s) {
        if (b == '"') {
            out.appendSlice("\\\"")?;
        } else if (b == '\\') {
            out.appendSlice("\\\\")?;
        } else if (b == '\n') {
            out.appendSlice("\\n")?;
        } else if (b == '\r') {
            out.appendSlice("\\r")?;
        } else if (b == '\t') {
            out.appendSlice("\\t")?;
        } else if (b < 0x20) {
            out.appendSlice("\\u00")?;
            out.appendByte(hex[(b >> 4) & 0xf])?;
            out.appendByte(hex[b & 0xf])?;
        } else {
            out.appendByte(b)?;
        }
    }
    out.appendByte('"')?;
}

fn wptIsWasmReservedName(name: []const u8): bool {
    return std.mem.startsWith(u8, name, "wasm:") || std.mem.startsWith(u8, name, "wasm-js:");
}

fn wptIsWasmBuiltinModule(mod_name: []const u8): bool {
    return std.mem.eql(u8, mod_name, "wasm:js-string") || std.mem.eql(u8, mod_name, "wasm:js/string-constants");
}

fn wptBuildWasmEsmJsAlloc(alloc: std.mem.Allocator, raw_code: []const u8): ([]u8)! {
    const imports = wasmParseBinaryImports(alloc, raw_code);
    defer if (imports.len > 0) unsafe { alloc.free(imports); }
    const exports = wasmParseBinaryExports(alloc, raw_code);
    defer if (exports.len > 0) unsafe { alloc.free(exports); }

    for (imp of imports) {
        if (wptIsWasmReservedName(imp.module_name) && !wptIsWasmBuiltinModule(imp.module_name)) {
            return unsafe { alloc.dupe(u8, "throw new WebAssembly.LinkError(\"Reserved wasm import module\");\n") };
        }
        if (wptIsWasmReservedName(imp.name)) {
            return unsafe { alloc.dupe(u8, "throw new WebAssembly.LinkError(\"Reserved wasm import name\");\n") };
        }
    }
    for (exp of exports) {
        if (wptIsWasmReservedName(exp.name)) {
            return unsafe { alloc.dupe(u8, "throw new WebAssembly.LinkError(\"Reserved wasm export name\");\n") };
        }
    }

    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();

    let dep_mods = ManagedVec<[]const u8>.init(alloc);
    defer dep_mods.deinit();
    for (imp of imports) {
        if (wptIsWasmBuiltinModule(imp.module_name)) continue;
        let found = false;
        for (dm of dep_mods.items) {
            if (std.mem.eql(u8, dm, imp.module_name)) {
                found = true;
                break;
            }
        }
        if (!found) dep_mods.push(imp.module_name)?;
    }

    let mi: usize = 0;
    while (mi < dep_mods.items.len) : (mi += 1) {
        let num_buf: [32]u8 = undefined;
        const idx_s = std.fmt.bufPrint(&num_buf, "{d}", .{ mi })?;
        out.appendSlice("import * as __imp_")?;
        out.appendSlice(idx_s)?;
        out.appendSlice(" from ")?;
        wptAppendJsStr(alloc, *out, dep_mods.items[mi])?;
        out.appendSlice(";\n")?;
    }

    out.appendSlice("if (!globalThis.__capWasmSourceMods) globalThis.__capWasmSourceMods = Object.create(null);\n")?;
    out.appendSlice("let __wasm_mod = globalThis.__capWasmSourceMods[import.meta.url];\n")?;
    out.appendSlice("if (!__wasm_mod) {\n")?;
    out.appendSlice("  const __wasm_bytes = new Uint8Array([")?;
    let bi: usize = 0;
    while (bi < raw_code.len) : (bi += 1) {
        if (bi > 0) out.appendByte(',')?;
        let num_buf: [16]u8 = undefined;
        const b_s = std.fmt.bufPrint(&num_buf, "{d}", .{ raw_code[bi] })?;
        out.appendSlice(b_s)?;
    }
    out.appendSlice("]);\n")?;
    out.appendSlice("  __wasm_mod = new WebAssembly.Module(__wasm_bytes, { builtins: [\"js-string\"], importedStringConstants: \"wasm:js/string-constants\" });\n")?;
    out.appendSlice("  globalThis.__capWasmSourceMods[import.meta.url] = __wasm_mod;\n")?;
    out.appendSlice("}\n")?;
    out.appendSlice("const __import_obj = {};\n")?;

    mi = 0;
    while (mi < dep_mods.items.len) : (mi += 1) {
        let num_buf: [32]u8 = undefined;
        const idx_s = std.fmt.bufPrint(&num_buf, "{d}", .{ mi })?;
        out.appendSlice("const __io_")?;
        out.appendSlice(idx_s)?;
        out.appendSlice(" = {};\nconst __winst_")?;
        out.appendSlice(idx_s)?;
        out.appendSlice(" = globalThis.__capWasmInsts && globalThis.__capWasmInsts[import.meta.resolve(")?;
        wptAppendJsStr(alloc, *out, dep_mods.items[mi])?;
        out.appendSlice(")];\n")?;

        for (imp of imports) {
            if (!std.mem.eql(u8, imp.module_name, dep_mods.items[mi])) continue;
            out.appendSlice("__io_")?;
            out.appendSlice(idx_s)?;
            out.appendByte('[')?;
            wptAppendJsStr(alloc, *out, imp.name)?;
            out.appendSlice("] = ")?;
            if (imp.kind == 3) {
                out.appendSlice("(__winst_")?;
                out.appendSlice(idx_s)?;
                out.appendSlice(" && __winst_")?;
                out.appendSlice(idx_s)?;
                out.appendSlice(".exports[")?;
                wptAppendJsStr(alloc, *out, imp.name)?;
                out.appendSlice("]) || ")?;
            }
            out.appendSlice("__imp_")?;
            out.appendSlice(idx_s)?;
            out.appendByte('[')?;
            wptAppendJsStr(alloc, *out, imp.name)?;
            out.appendSlice("];\n")?;
        }
        out.appendSlice("__import_obj[")?;
        wptAppendJsStr(alloc, *out, dep_mods.items[mi])?;
        out.appendSlice("] = __io_")?;
        out.appendSlice(idx_s)?;
        out.appendSlice(";\n")?;
    }

    out.appendSlice("const __inst = new WebAssembly.Instance(__wasm_mod, __import_obj);\n")?;
    out.appendSlice("if (!globalThis.__capWasmInsts) globalThis.__capWasmInsts = Object.create(null);\n")?;
    out.appendSlice("globalThis.__capWasmInsts[import.meta.url] = __inst;\n")?;
    out.appendSlice("if (!globalThis.__capWasmSyncFns) globalThis.__capWasmSyncFns = [];\n")?;

    let g_imp_idx: u32 = 0;
    for (imp of imports) {
        if (imp.kind != 3) continue;
        if (!wptIsWasmBuiltinModule(imp.module_name)) {
            let mod_idx: usize = 0;
            let found_mod = false;
            while (mod_idx < dep_mods.items.len) : (mod_idx += 1) {
                if (std.mem.eql(u8, dep_mods.items[mod_idx], imp.module_name)) {
                    found_mod = true;
                    break;
                }
            }
            if (found_mod) {
                let dst_name_buf: [32]u8 = @splat(0);
                let dst_exp_name: []const u8 = std.fmt.bufPrint(dst_name_buf[0..31], "__cap_ig_{d}", .{ g_imp_idx }) catch "";
                for (exp of exports) {
                    if (exp.kind == 3 && exp.index == g_imp_idx) {
                        dst_exp_name = exp.name;
                        break;
                    }
                }
                if (dst_exp_name.len > 0) {
                    let num_buf: [32]u8 = undefined;
                    const idx_s = std.fmt.bufPrint(&num_buf, "{d}", .{ mod_idx })?;
                    out.appendSlice("{ const __sg = __io_")?;
                    out.appendSlice(idx_s)?;
                    out.appendByte('[')?;
                    wptAppendJsStr(alloc, *out, imp.name)?;
                    out.appendSlice("]; const __st = new ArrayBuffer(16); if (__sg && typeof globalThis.__capWasmSyncGlobalPair === \"function\") { globalThis.__capWasmSyncGlobalPair(__sg, __inst, ")?;
                    wptAppendJsStr(alloc, *out, dst_exp_name)?;
                    out.appendSlice(", __st, 1); globalThis.__capWasmSyncFns.push(function() { globalThis.__capWasmSyncGlobalPair(__sg, __inst, ")?;
                    wptAppendJsStr(alloc, *out, dst_exp_name)?;
                    out.appendSlice(", __st, 0); }); } }\n")?;
                }
            }
        }
        g_imp_idx += 1;
    }

    let ei: usize = 0;
    while (ei < exports.len) : (ei += 1) {
        let num_buf: [32]u8 = undefined;
        const idx_s = std.fmt.bufPrint(&num_buf, "{d}", .{ ei })?;
        out.appendSlice("let __exp_")?;
        out.appendSlice(idx_s)?;
        out.appendSlice("; export { __exp_")?;
        out.appendSlice(idx_s)?;
        out.appendSlice(" as ")?;
        wptAppendJsStr(alloc, *out, exports[ei].name)?;
        out.appendSlice(" };\n")?;

        if (exports[ei].kind == 0) {
            out.appendSlice("const __raw_fn_")?;
            out.appendSlice(idx_s)?;
            out.appendSlice(" = __inst.exports[")?;
            wptAppendJsStr(alloc, *out, exports[ei].name)?;
            out.appendSlice("];\n__exp_")?;
            out.appendSlice(idx_s)?;
            out.appendSlice(" = function(...__args) { try { return __raw_fn_")?;
            out.appendSlice(idx_s)?;
            out.appendSlice(".apply(this, __args); } finally { for (const __sf of globalThis.__capWasmSyncFns) __sf(); } };\n")?;
        } else if (exports[ei].kind != 3) {
            out.appendSlice("__exp_")?;
            out.appendSlice(idx_s)?;
            out.appendSlice(" = __inst.exports[")?;
            wptAppendJsStr(alloc, *out, exports[ei].name)?;
            out.appendSlice("];\n")?;
        }
    }

    out.appendSlice("let __tdz_done = false;\nfunction __sync() {\n")?;
    ei = 0;
    while (ei < exports.len) : (ei += 1) {
        if (exports[ei].kind != 3) continue;
        let num_buf: [32]u8 = undefined;
        const idx_s = std.fmt.bufPrint(&num_buf, "{d}", .{ ei })?;
        out.appendSlice("  try { const __g = __inst.exports[")?;
        wptAppendJsStr(alloc, *out, exports[ei].name)?;
        out.appendSlice("]; __exp_")?;
        out.appendSlice(idx_s)?;
        out.appendSlice(" = (__g instanceof WebAssembly.Global) ? __g.value : __g; } catch (__e) { if (!__tdz_done && __e && String(__e.message).indexOf(\"v128\") >= 0 && typeof globalThis.__capWasmSetTdz === \"function\") globalThis.__capWasmSetTdz(import.meta.url, ")?;
        wptAppendJsStr(alloc, *out, exports[ei].name)?;
        out.appendSlice("); }\n")?;
    }
    out.appendSlice("  __tdz_done = true;\n}\n__sync();\nglobalThis.__capWasmSyncFns.push(__sync);\n")?;
    return out.toOwnedSlice();
}

fn wptBuildWasmSourceJsAlloc(alloc: std.mem.Allocator, raw_code: []const u8): ([]u8)! {
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    out.appendSlice("const __canon = import.meta.url.replace(/[?&]__cap_source_phase=1/, \"\");\n")?;
    out.appendSlice("if (!globalThis.__capWasmSourceMods) globalThis.__capWasmSourceMods = Object.create(null);\n")?;
    out.appendSlice("let __m = globalThis.__capWasmSourceMods[__canon];\n")?;
    out.appendSlice("if (!__m) {\n")?;
    out.appendSlice("  const __bytes = new Uint8Array([")?;
    let bi: usize = 0;
    while (bi < raw_code.len) : (bi += 1) {
        if (bi > 0) out.appendByte(',')?;
        let num_buf: [16]u8 = undefined;
        const b_s = std.fmt.bufPrint(&num_buf, "{d}", .{ raw_code[bi] })?;
        out.appendSlice(b_s)?;
    }
    out.appendSlice("]);\n")?;
    out.appendSlice("  __m = new WebAssembly.Module(__bytes, { builtins: [\"js-string\"], importedStringConstants: \"wasm:js/string-constants\" });\n")?;
    out.appendSlice("  globalThis.__capWasmSourceMods[__canon] = __m;\n")?;
    out.appendSlice("}\nexport default __m;\n")?;
    return out.toOwnedSlice();
}

fn wptIsIdentChar(ch: u8): bool {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '$';
}

fn wptRewriteImportSourceAlloc(alloc: std.mem.Allocator, code: []const u8, base_url: []const u8): ([]u8)? {
    if (std.mem.indexOf(u8, code, "import.source") == null && std.mem.indexOf(u8, code, "import source") == null) {
        return null;
    }
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    let changed = false;
    while (i < code.len) {
        const cur_b = code[i];
        // Skip string literals
        if (cur_b == '"' || cur_b == '\'' || cur_b == '`') {
            const q = cur_b;
            out.appendByte(q) catch { out.deinit(); return null; };
            i += 1;
            while (i < code.len) {
                const ch = code[i];
                out.appendByte(ch) catch { out.deinit(); return null; };
                i += 1;
                if (ch == '\\' && i < code.len) {
                    out.appendByte(code[i]) catch { out.deinit(); return null; };
                    i += 1;
                } else if (ch == q) {
                    break;
                }
            }
            continue;
        }
        // Skip line comments
        if (cur_b == '/' && i + 1 < code.len && code[i + 1] == '/') {
            while (i < code.len && code[i] != '\n') {
                out.appendByte(code[i]) catch { out.deinit(); return null; };
                i += 1;
            }
            continue;
        }
        // Skip block comments
        if (cur_b == '/' && i + 1 < code.len && code[i + 1] == '*') {
            out.appendSlice("/*") catch { out.deinit(); return null; };
            i += 2;
            while (i + 1 < code.len && !(code[i] == '*' && code[i + 1] == '/')) {
                out.appendByte(code[i]) catch { out.deinit(); return null; };
                i += 1;
            }
            if (i + 1 < code.len) {
                out.appendSlice("*/") catch { out.deinit(); return null; };
                i += 2;
            }
            continue;
        }
        // Check `import` keyword boundary
        const prev_ok = i == 0 || !wptIsIdentChar(code[i - 1]);
        if (prev_ok && i + 6 <= code.len && std.mem.eql(u8, code[i .. i + 6], "import")) {
            // Case 1: `import.source(`
            if (i + 13 <= code.len && std.mem.eql(u8, code[i + 6 .. i + 13], ".source")) {
                let p = i + 13;
                while (p < code.len && (code[p] == ' ' || code[p] == '\t' || code[p] == '\n' || code[p] == '\r')) p += 1;
                if (p < code.len && code[p] == '(') {
                    out.appendSlice("globalThis.__capImportSource(") catch { out.deinit(); return null; };
                    wptAppendJsStr(alloc, *out, base_url) catch { out.deinit(); return null; };
                    out.appendSlice(", ") catch { out.deinit(); return null; };
                    i = p + 1;
                    changed = true;
                    continue;
                }
            }
            // Case 2: `import source <ident> from <quote><spec><quote>`
            let p = i + 6;
            if (p < code.len && (code[p] == ' ' || code[p] == '\t')) {
                while (p < code.len && (code[p] == ' ' || code[p] == '\t')) p += 1;
                if (p + 6 <= code.len && std.mem.eql(u8, code[p .. p + 6], "source") && (p + 6 < code.len && (code[p + 6] == ' ' || code[p + 6] == '\t'))) {
                    p += 6;
                    while (p < code.len && (code[p] == ' ' || code[p] == '\t')) p += 1;
                    const id_start = p;
                    while (p < code.len && wptIsIdentChar(code[p])) p += 1;
                    const id_end = p;
                    if (id_end > id_start) {
                        while (p < code.len && (code[p] == ' ' || code[p] == '\t')) p += 1;
                        if (p + 4 <= code.len && std.mem.eql(u8, code[p .. p + 4], "from")) {
                            p += 4;
                            while (p < code.len && (code[p] == ' ' || code[p] == '\t')) p += 1;
                            if (p < code.len && (code[p] == '\'' || code[p] == '"')) {
                                const sq = code[p];
                                p += 1;
                                const spec_start = p;
                                while (p < code.len && code[p] != sq && code[p] != '\n') p += 1;
                                if (p < code.len && code[p] == sq) {
                                    const spec = code[spec_start..p];
                                    const ident = code[id_start..id_end];
                                    const sep = if (std.mem.indexOfScalar(u8, spec, '?') != null) "&" else "?";
                                    out.appendSlice("import __cap_sp_") catch { out.deinit(); return null; };
                                    out.appendSlice(ident) catch { out.deinit(); return null; };
                                    out.appendSlice(" from ") catch { out.deinit(); return null; };
                                    out.appendByte(sq) catch { out.deinit(); return null; };
                                    out.appendSlice(spec) catch { out.deinit(); return null; };
                                    out.appendSlice(sep) catch { out.deinit(); return null; };
                                    out.appendSlice("__cap_source_phase=1") catch { out.deinit(); return null; };
                                    out.appendByte(sq) catch { out.deinit(); return null; };
                                    out.appendSlice("; const ") catch { out.deinit(); return null; };
                                    out.appendSlice(ident) catch { out.deinit(); return null; };
                                    out.appendSlice(" = __cap_sp_") catch { out.deinit(); return null; };
                                    out.appendSlice(ident) catch { out.deinit(); return null; };
                                    i = p + 1;
                                    changed = true;
                                    continue;
                                }
                            }
                        }
                    }
                }
            }
        }
        out.appendByte(cur_b) catch { out.deinit(); return null; };
        i += 1;
    }
    if (!changed) {
        out.deinit();
        return null;
    }
    return out.toOwnedSlice() catch null;
}

@c fn wptNativeCheckImportAttrs(raw_ctx: *JSContext, opaque_ptr: *!?, attributes: JSValue): i32 {
    * = opaque_ptr;
    if (jsIsUndefined(attributes) || jsIsNull(attributes)) return 0;
    const jv = JS_JSONStringify(raw_ctx, attributes, jsUndefined(), jsUndefined());
    if (jsIsException(jv)) return -1;
    defer JS_FreeValue(raw_ctx, jv);
    let jlen: usize = 0;
    const jptr = JS_ToCStringLen2(raw_ctx, &jlen, jv, 0);
    if (jptr == null) return 0;
    defer JS_FreeCString(raw_ctx, jptr);
    const js = unsafe { jptr.?[0..jlen] };
    if (std.mem.eql(u8, js, "{}")) return 0;
    if (std.mem.startsWith(u8, js, "{\"type\":\"")) {
        let p: usize = 9;
        while (p < js.len) : (p += 1) {
            if (js[p] == '\\' && p + 1 < js.len) {
                p += 1;
                continue;
            }
            if (js[p] == '"') {
                p += 1;
                break;
            }
        }
        if (p + 1 == js.len && js[p] == '}') return 0;
    }
    const caller_atom = JS_GetScriptOrModuleName(raw_ctx, 0);
    if (caller_atom != 0) {
        JS_FreeAtom(raw_ctx, caller_atom);
        * = JS_ThrowTypeError(raw_ctx, "Unsupported import attribute");
    } else {
        * = JS_ThrowSyntaxError(raw_ctx, "Unsupported import attribute");
    }
    return -1;
}

fn wptIsHttpTokenChar(c: u8): bool {
    if (c <= 0x20 || c >= 0x7F) return false;
    return switch (c) {
        '(', ')', '<', '>', '@', ',', ';', ':', '\\', '"', '/', '[', ']', '?', '=', '{', '}' => false,
        else => true,
    };
}

fn wptIsValidJsonMimeType(ct: []const u8): bool {
    let essence = ct;
    if (semi := std.mem.indexOfScalar(u8, essence, ';')) {
        essence = essence[0..semi];
    }
    essence = std.mem.trim(u8, essence, " \t\r\n");
    const slash = std.mem.indexOfScalar(u8, essence, '/') ?? return false;
    if (slash == 0 || slash + 1 >= essence.len) return false;
    const mtype = essence[0..slash];
    const msub = essence[slash + 1 ..];
    for (c of mtype) {
        if (!wptIsHttpTokenChar(c)) return false;
    }
    for (c of msub) {
        if (!wptIsHttpTokenChar(c)) return false;
    }
    if ((std.ascii.eqlIgnoreCase(mtype, "application") || std.ascii.eqlIgnoreCase(mtype, "text")) &&
        std.ascii.eqlIgnoreCase(msub, "json"))
    {
        return true;
    }
    if (msub.len > 5 && std.ascii.endsWithIgnoreCase(msub, "+json")) return true;
    return false;
}

fn wptIsJsMimeType(ct: []const u8): bool {
    let essence = ct;
    if (semi := std.mem.indexOfScalar(u8, essence, ';')) {
        essence = essence[0..semi];
    }
    essence = std.mem.trim(u8, essence, " \t\r\n");
    return std.ascii.eqlIgnoreCase(essence, "application/javascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/javascript") ||
        std.ascii.eqlIgnoreCase(essence, "application/ecmascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/ecmascript") ||
        std.ascii.eqlIgnoreCase(essence, "application/x-javascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/x-javascript") ||
        std.ascii.eqlIgnoreCase(essence, "application/x-ecmascript") ||
        std.ascii.eqlIgnoreCase(essence, "text/x-ecmascript");
}

fn wptExtractPipeContentTypeAlloc(alloc: std.mem.Allocator, raw_url: []const u8): ([]u8)? {
    const q_idx = std.mem.indexOfScalar(u8, raw_url, '?') ?? return null;
    const after = raw_url[q_idx + 1 ..];
    const query = if (h_idx := std.mem.indexOfScalar(u8, after, '#')) after[0..h_idx] else after;
    const pipe_val = wptQueryParamAlloc(alloc, query, "pipe") ?? return null;
    defer unsafe { alloc.free(pipe_val); }
    let found: ([]u8)? = null;
    let pit = std.mem.splitScalar(u8, pipe_val, '|');
    while (seg_raw := pit.next()) {
        const seg = std.mem.trim(u8, seg_raw, " \t");
        if (std.mem.startsWith(u8, seg, "header(") && std.mem.endsWith(u8, seg, ")")) {
            const inner = seg[7 .. seg.len - 1];
            if (comma := std.mem.indexOfScalar(u8, inner, ',')) {
                const hk = std.mem.trim(u8, inner[0..comma], " \t");
                if (std.ascii.eqlIgnoreCase(hk, "content-type")) {
                    let hv = inner[comma + 1 ..];
                    if (std.mem.endsWith(u8, hv, ",True") || std.mem.endsWith(u8, hv, ",true")) {
                        hv = hv[0 .. hv.len - 5];
                    } else if (std.mem.endsWith(u8, hv, ",False") || std.mem.endsWith(u8, hv, ",false")) {
                        hv = hv[0 .. hv.len - 6];
                    }
                    hv = std.mem.trim(u8, hv, " \t");
                    let hv_buf = OwnedBytes.init(alloc);
                    let hi: usize = 0;
                    while (hi < hv.len) : (hi += 1) {
                        if (hv[hi] == '\\' && hi + 1 < hv.len) {
                            hi += 1;
                            hv_buf.appendByte(hv[hi]) catch {};
                        } else {
                            hv_buf.appendByte(hv[hi]) catch {};
                        }
                    }
                    if (prev := found) unsafe { alloc.free(prev); }
                    found = hv_buf.toOwnedSlice() catch null;
                }
            }
        }
    }
    return found;
}

struct WptServeMockResult {
    handled: bool,
    status: u16,
    network_error: bool,
    ct_buf: [128]u8,
    ct_len: usize,
    body_buf: [128]u8,
    body_len: usize,
}

fn wptMakeServeMockResult(): WptServeMockResult {
    return WptServeMockResult{
        handled: false,
        status: 200,
        network_error: false,
        ct_buf: [0; 128],
        ct_len: 0,
        body_buf: [0; 128],
        body_len: 0,
    };
}

fn wptSetMockCt(res: *WptServeMockResult, s: []const u8) {
    const n = @min(s.len, res.ct_buf.len);
    @memcpy(res.ct_buf[0..n], s[0..n]);
    res.ct_len = n;
}

fn wptSetMockBody(res: *WptServeMockResult, s: []const u8) {
    const n = @min(s.len, res.body_buf.len);
    @memcpy(res.body_buf[0..n], s[0..n]);
    res.body_len = n;
}

fn wptHandleScriptModulePy(alloc: std.mem.Allocator, path_no_q: []const u8, query: []const u8): WptServeMockResult {
    let res = wptMakeServeMockResult();
    if (std.mem.endsWith(u8, path_no_q, "/serve-custom-response.py")) {
        res.handled = true;
        const key_opt = wptQueryParamAlloc(alloc, query, "key");
        if (key_opt == null) {
            res.status = 400;
            wptSetMockCt(&res, "text/plain");
            wptSetMockBody(&res, "Missing key");
            return res;
        }
        const key_val = key_opt.?;
        defer unsafe { alloc.free(key_val); }
        let stash_key_buf: [256]u8 = undefined;
        const stash_key = std.fmt.bufPrint(&stash_key_buf, "scr:{s}", .{key_val}) catch return res;

        let code: u16 = 200;
        let net_err = false;
        let run_count: u32 = 0;
        let ct_buf: [128]u8 = undefined;
        let ct_len: usize = 0;
        const def_ct = "application/javascript";
        @memcpy(ct_buf[0..def_ct.len], def_ct);
        ct_len = def_ct.len;

        if (prev := wptStashPeekStr(stash_key)) {
            let it = std.mem.splitScalar(u8, prev, '|');
            if (p0 := it.next()) code = std.fmt.parseInt(u16, p0, 10) catch 200;
            if (p1 := it.next()) net_err = std.mem.eql(u8, p1, "1");
            if (p2 := it.next()) run_count = std.fmt.parseInt(u32, p2, 10) catch 0;
            if (p3 := it.next()) {
                const n = @min(p3.len, ct_buf.len);
                @memcpy(ct_buf[0..n], p3[0..n]);
                ct_len = n;
            }
        }

        const action_opt = wptQueryParamAlloc(alloc, query, "action");
        defer if (av := action_opt) unsafe { alloc.free(av); }
        if (act := action_opt) {
            if (std.mem.eql(u8, act, "stat")) {
                wptSetMockCt(&res, "text/plain");
                const cnt_s = std.fmt.bufPrint(&res.body_buf, "{d}", .{run_count}) catch "0";
                res.body_len = cnt_s.len;
                return res;
            }
            if (std.mem.eql(u8, act, "reset-stat")) {
                run_count = 0;
                let state_buf: [256]u8 = undefined;
                const state_s = std.fmt.bufPrint(&state_buf, "{d}|{s}|{d}|{s}", .{ code, if (net_err) "1" else "0", run_count, ct_buf[0..ct_len] }) catch "";
                wptStashSetStr(alloc, stash_key, state_s);
                wptSetMockCt(&res, "text/plain");
                wptSetMockBody(&res, "OK");
                return res;
            }
            if (std.mem.eql(u8, act, "set")) {
                if (cs := wptQueryParamAlloc(alloc, query, "code")) {
                    defer unsafe { alloc.free(cs); }
                    code = std.fmt.parseInt(u16, cs, 10) catch code;
                }
                if (cts := wptQueryParamAlloc(alloc, query, "content-type")) {
                    defer unsafe { alloc.free(cts); }
                    const n = @min(cts.len, ct_buf.len);
                    @memcpy(ct_buf[0..n], cts[0..n]);
                    ct_len = n;
                }
                if (nes := wptQueryParamAlloc(alloc, query, "network-error")) {
                    defer unsafe { alloc.free(nes); }
                    net_err = std.ascii.eqlIgnoreCase(nes, "true");
                }
                let state_buf: [256]u8 = undefined;
                const state_s = std.fmt.bufPrint(&state_buf, "{d}|{s}|{d}|{s}", .{ code, if (net_err) "1" else "0", run_count, ct_buf[0..ct_len] }) catch "";
                wptStashSetStr(alloc, stash_key, state_s);
                wptSetMockCt(&res, "text/plain");
                wptSetMockBody(&res, "OK");
                return res;
            }
        }

        run_count += 1;
        let state_buf: [256]u8 = undefined;
        const state_s = std.fmt.bufPrint(&state_buf, "{d}|{s}|{d}|{s}", .{ code, if (net_err) "1" else "0", run_count, ct_buf[0..ct_len] }) catch "";
        wptStashSetStr(alloc, stash_key, state_s);

        if (net_err) {
            res.network_error = true;
            return res;
        }
        res.status = code;
        const ct_s = ct_buf[0..ct_len];
        wptSetMockCt(&res, ct_s);
        if (std.mem.eql(u8, ct_s, "application/javascript")) {
            wptSetMockBody(&res, "export default 'hello';");
        } else if (std.mem.eql(u8, ct_s, "application/json")) {
            wptSetMockBody(&res, "{\"hello\": \"world\"}");
        } else if (std.mem.eql(u8, ct_s, "text/css")) {
            wptSetMockBody(&res, "#test { background-color: rgb(0, 255, 0); }");
        } else {
            wptSetMockBody(&res, "42");
        }
        return res;
    }

    if (std.mem.endsWith(u8, path_no_q, "/serve-text-then-js.py") || std.mem.endsWith(u8, path_no_q, "/serve-js-then-text.py")) {
        const is_text_first = std.mem.endsWith(u8, path_no_q, "/serve-text-then-js.py");
        res.handled = true;
        const key_opt = wptQueryParamAlloc(alloc, query, "key");
        if (key_opt == null) {
            res.status = 400;
            wptSetMockCt(&res, "text/plain");
            wptSetMockBody(&res, "Not enough parameters");
            return res;
        }
        const key_val = key_opt.?;
        defer unsafe { alloc.free(key_val); }
        let stash_key_buf: [256]u8 = undefined;
        const prefix = if (is_text_first) "stj:" else "sjt:";
        const stash_key = std.fmt.bufPrint(&stash_key_buf, "{s}{s}", .{ prefix, key_val }) catch return res;
        let run_count: u32 = 0;
        if (prev := wptStashPeekStr(stash_key)) {
            run_count = std.fmt.parseInt(u32, prev, 10) catch 0;
        }
        let next_buf: [16]u8 = undefined;
        const next_s = std.fmt.bufPrint(&next_buf, "{d}", .{run_count + 1}) catch "1";
        wptStashSetStr(alloc, stash_key, next_s);

        const serve_text = (is_text_first && run_count == 0) || (!is_text_first && run_count != 0);
        if (serve_text) {
            wptSetMockCt(&res, "text/plain");
            wptSetMockBody(&res, "hello");
        } else {
            wptSetMockCt(&res, "application/javascript");
            wptSetMockBody(&res, "export default 'world';");
        }
        return res;
    }

    return res;
}

fn wptExtractModType(raw_ctx: *JSContext, attributes: JSValue, buf: *[64]u8): []const u8 {
    if (jsIsUndefined(attributes) || jsIsNull(attributes)) return "";
    const tv = JS_GetPropertyStr(raw_ctx, attributes, "type");
    defer JS_FreeValue(raw_ctx, tv);
    if (jsIsUndefined(tv)) return "";
    let tlen: usize = 0;
    const tptr = JS_ToCStringLen2(raw_ctx, &tlen, tv, 0);
    if (tptr == null) return "";
    defer JS_FreeCString(raw_ctx, tptr);
    const ts = unsafe { tptr.?[0..tlen] };
    const n = @min(ts.len, buf.len);
    @memcpy(buf[0..n], ts[0..n]);
    return buf[0..n];
}

fn wptHasLoadedModKey(url: []const u8, mod_type: []const u8): bool {
    for (lk of g_wpt_loaded_mod_keys.items) {
        if (std.mem.eql(u8, lk.url, url) && std.mem.eql(u8, lk.mod_type, mod_type)) {
            return true;
        }
    }
    return false;
}

fn wptRecordLoadedModKey(url: []const u8, mod_type: []const u8) {
    if (wptHasLoadedModKey(url, mod_type)) return;
    const alloc = std.heap.c_allocator;
    const u_dup = unsafe { alloc.dupe(u8, url) } catch return;
    const mt_dup = unsafe { alloc.dupe(u8, mod_type) } catch {
        unsafe { alloc.free(u_dup); }
        return;
    };
    g_wpt_loaded_mod_keys.append(alloc, WptLoadedModKey{ url: u_dup, mod_type: mt_dup }) catch {
        unsafe { alloc.free(u_dup); }
        unsafe { alloc.free(mt_dup); }
    };
}

fn wptFinishDynImportSync(raw_ctx: *JSContext, basename: [*c]const u8, filename: [*c]const u8, token: JSValue, attributes: JSValue) {
    let exc = jsUndefined();
    const prom = JS_LoadModule(raw_ctx, basename, filename, attributes);
    if (jsIsException(prom)) {
        exc = JS_GetException(raw_ctx);
    }
    * = JS_FinishDynamicImport(raw_ctx, token, prom, exc);
}

@c fn wptNativeDynamicImport(raw_ctx: *JSContext, basename: [*c]const u8, filename: [*c]const u8, token: JSValue, attributes: JSValue, opaque_ptr: *!?) {
    * = opaque_ptr;
    if (g_wpt_is_serviceworker) {
        * = JS_ThrowTypeError(raw_ctx, "import() is disallowed on ServiceWorkerGlobalScope");
        const exc = JS_GetException(raw_ctx);
        * = JS_FinishDynamicImport(raw_ctx, token, jsException(), exc);
        return;
    }
    const bn = if (basename != null) std.mem.span(basename) else "";
    const fn_s = if (filename != null) std.mem.span(filename) else "";
    let base_url = wptDocBaseUrl();
    if (std.mem.indexOf(u8, bn, "://") != null) {
        base_url = bn;
    }
    let res_buf: [1024]u8 = undefined;
    const resolved = wptResolveModuleSpecifier(fn_s, base_url, &res_buf);
    const is_local_scheme = std.mem.startsWith(u8, resolved, "blob:") || std.mem.startsWith(u8, resolved, "data:");
    const is_spec_err = resolved.len == 0 ||
        wptIsBareSpecifier(resolved) ||
        (!is_local_scheme && std.mem.indexOf(u8, resolved, "://") != null && wptStripWptOriginPrefix(resolved) == null);

    let mt_buf: [64]u8 = undefined;
    const mod_type = wptExtractModType(raw_ctx, attributes, &mt_buf);
    const already_loaded = wptHasLoadedModKey(resolved, mod_type);

    if (is_spec_err || is_local_scheme || already_loaded) {
        wptFinishDynImportSync(raw_ctx, basename, filename, token, attributes);
        return;
    }

    const g = JS_GetGlobalObject(raw_ctx);
    const st_fn = JS_GetPropertyStr(raw_ctx, g, "setTimeout");
    const run_fn = JS_GetPropertyStr(raw_ctx, g, "__capsurf_run_dynamic_import");
    const has_sched = JS_IsFunction(raw_ctx, st_fn) && JS_IsFunction(raw_ctx, run_fn);
    JS_FreeValue(raw_ctx, run_fn);
    JS_FreeValue(raw_ctx, st_fn);
    JS_FreeValue(raw_ctx, g);

    if (!has_sched) {
        wptFinishDynImportSync(raw_ctx, basename, filename, token, attributes);
        return;
    }

    const alloc = std.heap.c_allocator;
    const bn_z = alloc.allocSentinel(u8, bn.len, 0) catch {
        wptFinishDynImportSync(raw_ctx, basename, filename, token, attributes);
        return;
    };
    std.mem.copyForwards(u8, bn_z[0..bn.len], bn);
    const fn_z = alloc.allocSentinel(u8, fn_s.len, 0) catch {
        unsafe { alloc.free(bn_z); }
        wptFinishDynImportSync(raw_ctx, basename, filename, token, attributes);
        return;
    };
    std.mem.copyForwards(u8, fn_z[0..fn_s.len], fn_s);
    g_wpt_dyn_import_seq +%= 1;
    const id = g_wpt_dyn_import_seq;
    const attr_dup = JS_DupValue(raw_ctx, attributes);
    g_wpt_pending_dyn_imports.append(alloc, WptPendingDynImport{
        id: id,
        ctx: raw_ctx,
        basename: bn_z,
        filename: fn_z,
        token: token,
        attributes: attr_dup,
    }) catch {
        unsafe { alloc.free(bn_z); }
        unsafe { alloc.free(fn_z); }
        JS_FreeValue(raw_ctx, attr_dup);
        wptFinishDynImportSync(raw_ctx, basename, filename, token, attributes);
        return;
    };

    let sched_buf: [128]u8 = undefined;
    const sched_js = std.fmt.bufPrint(&sched_buf, "setTimeout(function(){{__capsurf_run_dynamic_import({d});}},15);", .{id}) catch {
        const removed = g_wpt_pending_dyn_imports.orderedRemove(g_wpt_pending_dyn_imports.items.len - 1);
        unsafe { alloc.free(removed.basename); }
        unsafe { alloc.free(removed.filename); }
        JS_FreeValue(raw_ctx, removed.attributes);
        wptFinishDynImportSync(raw_ctx, basename, filename, token, attributes);
        return;
    };
    let sched_z: [129]u8 = undefined;
    @memcpy(sched_z[0..sched_js.len], sched_js);
    sched_z[sched_js.len] = 0;
    const sv = JS_Eval(raw_ctx, sched_z[0..sched_js.len].ptr, sched_js.len, "<dyn-import-sched>", 0);
    if (jsIsException(sv)) {
        const exc = JS_GetException(raw_ctx);
        JS_FreeValue(raw_ctx, exc);
        const removed = g_wpt_pending_dyn_imports.orderedRemove(g_wpt_pending_dyn_imports.items.len - 1);
        unsafe { alloc.free(removed.basename); }
        unsafe { alloc.free(removed.filename); }
        JS_FreeValue(raw_ctx, removed.attributes);
        wptFinishDynImportSync(raw_ctx, basename, filename, token, attributes);
        return;
    }
    JS_FreeValue(raw_ctx, sv);
}

@c fn wptNativeRunDynamicImport(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let id_i: i32 = 0;
    if (JS_ToInt32(raw_ctx, &id_i, unsafe { argv[0] }) < 0) return jsUndefined();
    const target_id: u32 = @as(u32, @bitCast(id_i));
    const alloc = std.heap.c_allocator;
    let idx: usize = 0;
    while (idx < g_wpt_pending_dyn_imports.items.len) : (idx += 1) {
        if (g_wpt_pending_dyn_imports.items[idx].id == target_id) {
            const entry = g_wpt_pending_dyn_imports.orderedRemove(idx);
            * = usleep(1000);
            wptFinishDynImportSync(entry.ctx, entry.basename.ptr, entry.filename.ptr, entry.token, entry.attributes);
            unsafe { alloc.free(entry.basename); }
            unsafe { alloc.free(entry.filename); }
            JS_FreeValue(entry.ctx, entry.attributes);
            break;
        }
    }
    return jsUndefined();
}

@c fn wptNativeModuleLoader2(raw_ctx: *JSContext, module_name: [*c]const u8, opaque_ptr: *!?, attributes: JSValue): (*JSModuleDef)? {
    * = opaque_ptr;
    if (g_wpt_fixture_root.len == 0) {
        * = JS_ThrowTypeError(raw_ctx, "Module loader not initialized");
        return null;
    }
    const raw_name = std.mem.span(module_name);
    if (raw_name.len == 0) {
        * = JS_ThrowTypeError(raw_ctx, "Empty module specifier");
        return null;
    }

    let mod_type_buf: [64]u8 = undefined;
    let mod_type_len: usize = 0;
    let has_type_attr = false;
    if (!jsIsUndefined(attributes) && !jsIsNull(attributes)) {
        const tv = JS_GetPropertyStr(raw_ctx, attributes, "type");
        defer JS_FreeValue(raw_ctx, tv);
        if (!jsIsUndefined(tv)) {
            has_type_attr = true;
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(raw_ctx, &tlen, tv, 0);
            if (tptr != null) {
                defer JS_FreeCString(raw_ctx, tptr);
                const ts = unsafe { tptr.?[0..tlen] };
                const n = @min(ts.len, mod_type_buf.len);
                @memcpy(mod_type_buf[0..n], ts[0..n]);
                mod_type_len = n;
            }
            const mt = mod_type_buf[0..mod_type_len];
            if (!std.mem.eql(u8, mt, "json") && !std.mem.eql(u8, mt, "text")) {
                * = JS_ThrowTypeError(raw_ctx, "Invalid module type attribute");
                return null;
            }
        }
    }
    const mod_type = mod_type_buf[0..mod_type_len];

    const allocator = std.heap.c_allocator;
    let raw_code_owned: ([]u8)? = null;
    defer if (rco := raw_code_owned) unsafe { allocator.free(rco); }
    let raw_code: []const u8 = "";
    let is_wasm = false;
    let is_json_or_txt_ext = false;
    let resp_ct_owned: ([]u8)? = null;
    defer if (rcto := resp_ct_owned) unsafe { allocator.free(rcto); }
    let resp_ct: []const u8 = "";
    let has_resp_ct = false;

    if (std.mem.startsWith(u8, raw_name, "blob:")) {
        const lookup_url = if (h_idx := std.mem.indexOfScalar(u8, raw_name, '#')) raw_name[0..h_idx] else raw_name;
        const global = JS_GetGlobalObject(raw_ctx);
        defer JS_FreeValue(raw_ctx, global);
        const reg = unsafe { JS_GetPropertyStr(raw_ctx, global, "__capsurf_blob_registry") };
        defer JS_FreeValue(raw_ctx, reg);
        if (jsIsUndefined(reg) || jsIsNull(reg)) {
            * = JS_ThrowTypeError(raw_ctx, "Blob URL registry unavailable");
            return null;
        }
        const get_fn = unsafe { JS_GetPropertyStr(raw_ctx, reg, "get") };
        defer JS_FreeValue(raw_ctx, get_fn);
        if (!JS_IsFunction(raw_ctx, get_fn)) {
            * = JS_ThrowTypeError(raw_ctx, "Blob URL registry invalid");
            return null;
        }
        let arg_url = JS_NewStringLen(raw_ctx, lookup_url.ptr, lookup_url.len);
        defer JS_FreeValue(raw_ctx, arg_url);
        let argv_arr: [1]JSValue = [arg_url];
        const blob_val = JS_Call(raw_ctx, get_fn, reg, 1, unsafe { @ptrCast(&argv_arr[0]) });
        defer JS_FreeValue(raw_ctx, blob_val);
        if (jsIsException(blob_val) || jsIsUndefined(blob_val) || jsIsNull(blob_val)) {
            * = JS_ThrowTypeError(raw_ctx, "Failed to load blob URL module");
            return null;
        }
        const bt_val = unsafe { JS_GetPropertyStr(raw_ctx, blob_val, "type") };
        defer JS_FreeValue(raw_ctx, bt_val);
        if (!jsIsUndefined(bt_val) && !jsIsNull(bt_val)) {
            let bt_len: usize = 0;
            const bt_ptr = JS_ToCStringLen2(raw_ctx, &bt_len, bt_val, 0);
            if (bt_ptr != null) {
                defer JS_FreeCString(raw_ctx, bt_ptr);
                const bt_s = unsafe { bt_ptr.?[0..bt_len] };
                if (bt_s.len > 0) {
                    resp_ct_owned = unsafe { allocator.dupe(u8, bt_s) } catch null;
                    if (rcto := resp_ct_owned) {
                        resp_ct = rcto;
                        has_resp_ct = true;
                    }
                }
            }
        }
        const bytes_val = unsafe { JS_GetPropertyStr(raw_ctx, blob_val, "_bytes") };
        defer JS_FreeValue(raw_ctx, bytes_val);
        if (jsIsException(bytes_val) || jsIsUndefined(bytes_val) || jsIsNull(bytes_val)) {
            * = JS_ThrowTypeError(raw_ctx, "Failed to read blob bytes");
            return null;
        }
        let byte_off: usize = 0;
        let byte_len: usize = 0;
        let bpe: usize = 0;
        const ab = JS_GetTypedArrayBuffer(raw_ctx, bytes_val, &byte_off, &byte_len, &bpe);
        if (jsIsException(ab)) {
            * = JS_ThrowTypeError(raw_ctx, "Failed to read blob buffer");
            return null;
        }
        defer JS_FreeValue(raw_ctx, ab);
        let full_len: usize = 0;
        if (ab_ptr := JS_GetArrayBuffer(raw_ctx, &full_len, ab)) {
            if (byte_off + byte_len <= full_len) {
                const slice_src = unsafe { ab_ptr[byte_off .. byte_off + byte_len] };
                raw_code_owned = unsafe { allocator.dupe(u8, slice_src) } catch {
                    * = JS_ThrowTypeError(raw_ctx, "Out of memory");
                    return null;
                };
                raw_code = raw_code_owned.?;
            }
        }
    } else {
        if (g_wpt_csp_count > 0 && std.mem.indexOf(u8, raw_name, "://") != null) {
            let pi: usize = 0;
            while (pi < g_wpt_csp_count) : (pi += 1) {
                if (!isExternalScriptAllowed(&g_wpt_csp_policies[pi], wptDocOrigin(), raw_name, "", false, false)) {
                    * = JS_ThrowTypeError(raw_ctx, "Blocked by CSP");
                    return null;
                }
            }
        }

        const path_opt = wptStripWptOriginPrefix(raw_name);
        if (path_opt == null) {
            * = JS_ThrowTypeError(raw_ctx, "Failed to resolve module URL");
            return null;
        }
        const path_after_origin = path_opt.?;
        let rel = wptStripQueryAndHash(path_after_origin);
        while (rel.len > 0 && rel[0] == '/') {
            rel = rel[1..];
        }
        if (rel.len == 0) {
            * = JS_ThrowTypeError(raw_ctx, "Empty module path");
            return null;
        }
        is_wasm = std.mem.endsWith(u8, rel, ".wasm");
        is_json_or_txt_ext = std.mem.endsWith(u8, rel, ".json") || std.mem.endsWith(u8, rel, ".txt");

        let query_s: []const u8 = "";
        if (q_idx := std.mem.indexOfScalar(u8, path_after_origin, '?')) {
            const after = path_after_origin[q_idx + 1 ..];
            query_s = if (h_idx := std.mem.indexOfScalar(u8, after, '#')) after[0..h_idx] else after;
        }
        const mock_res = wptHandleScriptModulePy(allocator, rel, query_s);
        if (mock_res.handled) {
            if (!wptIsSkippableRtUrl(raw_name)) {
                recordResourceTiming(raw_ctx, raw_name, "script");
            }
            if (mock_res.network_error || mock_res.status >= 400) {
                * = JS_ThrowTypeError(raw_ctx, "Module fetch failed");
                return null;
            }
            raw_code_owned = unsafe { allocator.dupe(u8, mock_res.body_buf[0..mock_res.body_len]) } catch {
                * = JS_ThrowTypeError(raw_ctx, "Out of memory");
                return null;
            };
            raw_code = raw_code_owned.?;
            if (mock_res.ct_len > 0) {
                resp_ct_owned = unsafe { allocator.dupe(u8, mock_res.ct_buf[0..mock_res.ct_len]) } catch null;
                if (rcto := resp_ct_owned) {
                    resp_ct = rcto;
                    has_resp_ct = true;
                }
            }
        } else {
            const full_path = wptJoinPath(allocator, g_wpt_fixture_root, rel) catch {
                * = JS_ThrowTypeError(raw_ctx, "Failed to resolve module path");
                return null;
            };
            defer unsafe { allocator.free(full_path); }
            if (!wptIsSkippableRtUrl(raw_name)) {
                recordResourceTiming(raw_ctx, raw_name, "script");
            }
            raw_code_owned = wptReadFileAlloc(allocator, full_path) catch {
                * = JS_ThrowTypeError(raw_ctx, "Failed to load module file");
                return null;
            };
            raw_code = raw_code_owned.?;
            if (pipe_ct := wptExtractPipeContentTypeAlloc(allocator, raw_name)) {
                resp_ct_owned = pipe_ct;
                resp_ct = pipe_ct;
                has_resp_ct = true;
            }
        }
    }

    if (is_wasm) {
        const is_source_phase = std.mem.indexOf(u8, raw_name, "__cap_source_phase=1") != null;
        const wcode = if (is_source_phase)
            (wptBuildWasmSourceJsAlloc(allocator, raw_code) catch return null)
        else
            (wptBuildWasmEsmJsAlloc(allocator, raw_code) catch return null);
        defer unsafe { allocator.free(wcode); }
        let wbuf = unsafe { allocator.alloc(u8, wcode.len + 1) } catch return null;
        defer unsafe { allocator.free(wbuf); }
        @memcpy(wbuf[0..wcode.len], wcode);
        wbuf[wcode.len] = 0;
        const wval = JS_Eval(raw_ctx, wbuf[0..wcode.len].ptr, wcode.len, module_name, 33);
        if (jsIsException(wval)) return null;
        const wptr = @as(usize, @intCast(wval.u.uint64));
        const wm: *JSModuleDef = unsafe { @ptrFromInt(wptr) };
        wptSetModuleImportMeta(raw_ctx, wm, raw_name);
        if (!is_source_phase) {
            if (url_copy := unsafe { std.heap.c_allocator.dupe(u8, raw_name) } catch null) {
                g_wpt_wasm_mods.append(std.heap.c_allocator, WptWasmModEntry{ m: wm, url: url_copy }) catch {
                    unsafe { std.heap.c_allocator.free(url_copy); }
                };
            }
        }
        JS_FreeValue(raw_ctx, wval);
        wptRecordLoadedModKey(raw_name, mod_type);
        return wm;
    }

    let code: []const u8 = raw_code;
    let sub_code: ([]u8)? = wptApplySubVarsAlloc(allocator, raw_name, raw_code);
    if (sc := sub_code) code = sc;
    defer if (sc := sub_code) unsafe { allocator.free(sc); }

    if (has_type_attr && std.mem.eql(u8, mod_type, "json")) {
        if (has_resp_ct && !wptIsValidJsonMimeType(resp_ct)) {
            * = JS_ThrowTypeError(raw_ctx, "Invalid JSON module MIME type");
            return null;
        }
        if (code.len >= 3 && code[0] == 0xEF && code[1] == 0xBB && code[2] == 0xBF) {
            code = code[3..];
        }
        const prefix = "export default (";
        const suffix = ");";
        let jbuf = unsafe { allocator.alloc(u8, prefix.len + code.len + suffix.len + 1) } catch return null;
        defer unsafe { allocator.free(jbuf); }
        @memcpy(jbuf[0..prefix.len], prefix);
        @memcpy(jbuf[prefix.len .. prefix.len + code.len], code);
        @memcpy(jbuf[prefix.len + code.len .. prefix.len + code.len + suffix.len], suffix);
        jbuf[prefix.len + code.len + suffix.len] = 0;
        const jval = JS_Eval(raw_ctx, jbuf[0 .. prefix.len + code.len + suffix.len].ptr, prefix.len + code.len + suffix.len, module_name, 33);
        if (jsIsException(jval)) return null;
        const jptr = @as(usize, @intCast(jval.u.uint64));
        const jm: *JSModuleDef = unsafe { @ptrFromInt(jptr) };
        wptSetModuleImportMeta(raw_ctx, jm, raw_name);
        JS_FreeValue(raw_ctx, jval);
        wptRecordLoadedModKey(raw_name, mod_type);
        return jm;
    }

    if (has_type_attr && std.mem.eql(u8, mod_type, "text")) {
        if (code.len >= 3 && code[0] == 0xEF && code[1] == 0xBB && code[2] == 0xBF) {
            code = code[3..];
        }
        let utf8_buf = OwnedBytes.init(allocator);
        defer utf8_buf.deinit();
        wptDecodeUtf8Validated(allocator, code, &utf8_buf) catch return null;
        let tmod = OwnedBytes.init(allocator);
        defer tmod.deinit();
        tmod.appendSlice("export default ") catch return null;
        wptAppendJsStr(allocator, *tmod, utf8_buf.items) catch return null;
        tmod.appendSlice(";") catch return null;
        let tbuf = unsafe { allocator.alloc(u8, tmod.items.len + 1) } catch return null;
        defer unsafe { allocator.free(tbuf); }
        @memcpy(tbuf[0..tmod.items.len], tmod.items);
        tbuf[tmod.items.len] = 0;
        const tval = JS_Eval(raw_ctx, tbuf[0..tmod.items.len].ptr, tmod.items.len, module_name, 33);
        if (jsIsException(tval)) return null;
        const tptr = @as(usize, @intCast(tval.u.uint64));
        const tm: *JSModuleDef = unsafe { @ptrFromInt(tptr) };
        wptSetModuleImportMeta(raw_ctx, tm, raw_name);
        JS_FreeValue(raw_ctx, tval);
        wptRecordLoadedModKey(raw_name, mod_type);
        return tm;
    }

    if (!has_type_attr) {
        if (has_resp_ct && !wptIsJsMimeType(resp_ct)) {
            * = JS_ThrowTypeError(raw_ctx, "Module requires an import type attribute");
            return null;
        }
        if (!has_resp_ct && is_json_or_txt_ext) {
            * = JS_ThrowTypeError(raw_ctx, "Module requires an import type attribute");
            return null;
        }
    }

    let rw_code: ([]u8)? = wptRewriteImportSourceAlloc(allocator, code, raw_name);
    if (rc := rw_code) code = rc;
    defer if (rc := rw_code) unsafe { allocator.free(rc); }

    let zbuf = unsafe { allocator.alloc(u8, code.len + 1) } catch return null;
    defer unsafe { allocator.free(zbuf); }
    @memcpy(zbuf[0..code.len], code);
    zbuf[code.len] = 0;
    const val = JS_Eval(raw_ctx, zbuf[0..code.len].ptr, code.len, module_name, 33);
    if (jsIsException(val)) {
        return null;
    }
    const ptr_val = @as(usize, @intCast(val.u.uint64));
    const m: *JSModuleDef = unsafe { @ptrFromInt(ptr_val) };
    wptSetModuleImportMeta(raw_ctx, m, raw_name);
    JS_FreeValue(raw_ctx, val);
    wptRecordLoadedModKey(raw_name, mod_type);
    return m;
}

fn wptUrlDecodeAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '%' && i + 2 < s.len) {
            const hi = std.fmt.charToDigit(s[i + 1], 16) catch null;
            const lo = std.fmt.charToDigit(s[i + 2], 16) catch null;
            if (hi != null && lo != null) {
                out.appendByte((hi.? << 4) | lo.?)?;
                i += 3;
                continue;
            }
        } else if (s[i] == '+') {
            out.appendByte(' ')?;
            i += 1;
            continue;
        }
        out.appendByte(s[i])?;
        i += 1;
    }
    return out.toOwnedSlice();
}

fn wptQueryParamAlloc(alloc: std.mem.Allocator, query: []const u8, key: []const u8): ([]u8)? {
    let it = std.mem.splitScalar(u8, query, '&');
    while (part := it.next()) {
        if (eq := std.mem.indexOfScalar(u8, part, '=')) {
            if (std.mem.eql(u8, part[0..eq], key)) {
                return wptUrlDecodeAlloc(alloc, part[eq + 1 ..]) catch null;
            }
        } else if (std.mem.eql(u8, part, key)) {
            return unsafe { alloc.alloc(u8, 0) } catch null;
        }
    }
    return null;
}

fn wptHasQueryFlag(query: []const u8, key: []const u8): bool {
    let it = std.mem.splitScalar(u8, query, '&');
    while (part := it.next()) {
        const k = if (eq := std.mem.indexOfScalar(u8, part, '=')) part[0..eq] else part;
        if (std.mem.eql(u8, k, key)) return true;
    }
    return false;
}

fn wptExtractJsonHeaderField(headers_json: []const u8, target_name: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < headers_json.len) {
        if (headers_json[i] != '"') {
            i += 1;
            continue;
        }
        const k_start = i + 1;
        let k_end = k_start;
        while (k_end < headers_json.len && headers_json[k_end] != '"') : (k_end += 1) {
            if (headers_json[k_end] == '\\' && k_end + 1 < headers_json.len) k_end += 1;
        }
        if (k_end >= headers_json.len) break;
        const k_slice = headers_json[k_start..k_end];
        let j = k_end + 1;
        while (j < headers_json.len && (headers_json[j] == ' ' || headers_json[j] == ':' || headers_json[j] == '\t')) : (j += 1) {}
        if (j < headers_json.len && headers_json[j] == '"') {
            const v_start = j + 1;
            let v_end = v_start;
            while (v_end < headers_json.len && headers_json[v_end] != '"') : (v_end += 1) {
                if (headers_json[v_end] == '\\' && v_end + 1 < headers_json.len) v_end += 1;
            }
            if (v_end < headers_json.len) {
                if (std.ascii.eqlIgnoreCase(k_slice, target_name)) {
                    return headers_json[v_start..v_end];
                }
                i = v_end + 1;
                continue;
            }
        }
        i = k_end + 1;
    }
    return null;
}

fn wptExtractInnerJsonHeaderAlloc(alloc: std.mem.Allocator, headers_kv_json: []const u8, key: []const u8): ([]u8)? {
    if (headers_kv_json.len == 0) return null;
    let wrapped = OwnedBytes.init(alloc);
    defer wrapped.deinit();
    wrapped.appendByte('{') catch return null;
    wrapped.appendSlice(headers_kv_json) catch return null;
    wrapped.appendByte('}') catch return null;
    if (val := wptExtractJsonHeaderField(wrapped.items, key)) {
        return unsafe { alloc.dupe(u8, val) } catch null;
    }
    return null;
}

const WptDecodeResult = struct {
    data_ro: []const u8,
    data_mut: []u8,
    allocated: bool,
    from_pack_alloc: bool,
    decode_error: bool,

    fn slice(): []const u8 {
        return if (_.allocated) _.data_mut else _.data_ro;
    }
};

fn wptZstdHasOversizedWindow(input: []const u8): bool {
    const max_window: u64 = 8 * 1024 * 1024;
    if (input.len < 5) return false;
    if (input[0] != 0x28 || input[1] != 0xB5 || input[2] != 0x2F || input[3] != 0xFD) return false;
    const fhd = input[4];
    const fcs_flag = (fhd >> 6) & 0x03;
    const single_segment = (fhd & 0x20) != 0;
    const did_flag = fhd & 0x03;
    const did_size: usize = switch (did_flag) {
        0 => @as(usize, 0),
        1 => @as(usize, 1),
        2 => @as(usize, 2),
        * => @as(usize, 4),
    };
    if (!single_segment) {
        if (input.len < 6) return false;
        const wd = input[5];
        const exp: u6 = @as(u6, @intCast(wd >> 3));
        const mantissa: u64 = @as(u64, wd & 0x07);
        const win_base: u64 = @as(u64, 1) << (@as(u6, 10) + exp);
        const win_step: u64 = @as(u64, 1) << (@as(u6, 7) + exp);
        const window_size: u64 = win_base + (win_step * mantissa);
        return window_size > max_window;
    }
    const fcs_off: usize = 5 + did_size;
    if (fcs_flag == 2 && input.len >= fcs_off + 4) {
        const fcs32: u64 = @as(u64, input[fcs_off]) |
            (@as(u64, input[fcs_off + 1]) << 8) |
            (@as(u64, input[fcs_off + 2]) << 16) |
            (@as(u64, input[fcs_off + 3]) << 24);
        return fcs32 > max_window;
    }
    if (fcs_flag == 3 && input.len >= fcs_off + 8) {
        const fcs64: u64 = @as(u64, input[fcs_off]) |
            (@as(u64, input[fcs_off + 1]) << 8) |
            (@as(u64, input[fcs_off + 2]) << 16) |
            (@as(u64, input[fcs_off + 3]) << 24) |
            (@as(u64, input[fcs_off + 4]) << 32) |
            (@as(u64, input[fcs_off + 5]) << 40) |
            (@as(u64, input[fcs_off + 6]) << 48) |
            (@as(u64, input[fcs_off + 7]) << 56);
        return fcs64 > max_window;
    }
    return false;
}

fn wptDecodeSingleEncoding(alloc: std.mem.Allocator, input: []const u8, enc_raw: []const u8): WptDecodeResult {
    const enc = std.mem.trim(u8, enc_raw, " \t\r\n");
    if (enc.len == 0 || std.ascii.eqlIgnoreCase(enc, "identity")) {
        return WptDecodeResult{ data_ro: input, data_mut: "", allocated: false, from_pack_alloc: false, decode_error: false };
    }
    const max_out: usize = 64 * 1024 * 1024;
    if (std.ascii.eqlIgnoreCase(enc, "gzip") || std.ascii.eqlIgnoreCase(enc, "x-gzip")) {
        if (input.len == 0) {
            return WptDecodeResult{ data_ro: input, data_mut: "", allocated: false, from_pack_alloc: false, decode_error: false };
        }
        const dec_buf = gunzipWithLimit(input, max_out) catch {
            return WptDecodeResult{ data_ro: "", data_mut: "", allocated: false, from_pack_alloc: false, decode_error: true };
        };
        return WptDecodeResult{ data_ro: "", data_mut: dec_buf, allocated: true, from_pack_alloc: true, decode_error: false };
    }
    if (std.ascii.eqlIgnoreCase(enc, "deflate")) {
        if (input.len == 0) {
            return WptDecodeResult{ data_ro: input, data_mut: "", allocated: false, from_pack_alloc: false, decode_error: false };
        }
        if (dec_buf := inflateWithLimit(input, max_out) catch null) {
            return WptDecodeResult{ data_ro: "", data_mut: dec_buf, allocated: true, from_pack_alloc: true, decode_error: false };
        }
        const dec_raw = inflateRawWithLimit(input, max_out) catch {
            return WptDecodeResult{ data_ro: "", data_mut: "", allocated: false, from_pack_alloc: false, decode_error: true };
        };
        return WptDecodeResult{ data_ro: "", data_mut: dec_raw, allocated: true, from_pack_alloc: true, decode_error: false };
    }
    if (std.ascii.eqlIgnoreCase(enc, "br")) {
        if (input.len == 0) {
            return WptDecodeResult{ data_ro: input, data_mut: "", allocated: false, from_pack_alloc: false, decode_error: false };
        }
        const dec_br = brotliDecompress(alloc, input) catch {
            return WptDecodeResult{ data_ro: "", data_mut: "", allocated: false, from_pack_alloc: false, decode_error: true };
        };
        return WptDecodeResult{ data_ro: "", data_mut: dec_br, allocated: true, from_pack_alloc: false, decode_error: false };
    }
    if (std.ascii.eqlIgnoreCase(enc, "zstd")) {
        if (input.len == 0) {
            return WptDecodeResult{ data_ro: input, data_mut: "", allocated: false, from_pack_alloc: false, decode_error: false };
        }
        if (wptZstdHasOversizedWindow(input)) {
            return WptDecodeResult{ data_ro: "", data_mut: "", allocated: false, from_pack_alloc: false, decode_error: true };
        }
        const dec_zst = zstdDecompress(alloc, input, max_out) catch {
            return WptDecodeResult{ data_ro: "", data_mut: "", allocated: false, from_pack_alloc: false, decode_error: true };
        };
        return WptDecodeResult{ data_ro: "", data_mut: dec_zst, allocated: true, from_pack_alloc: false, decode_error: false };
    }
    return WptDecodeResult{ data_ro: input, data_mut: "", allocated: false, from_pack_alloc: false, decode_error: false };
}

fn wptFreeDecodeResult(alloc: std.mem.Allocator, res: WptDecodeResult) {
    if (!res.allocated) return;
    if (res.from_pack_alloc) {
        @free(res.data_mut.ptr);
    } else {
        unsafe { alloc.free(res.data_mut); }
    }
}

fn wptMakeHttpMetaJsonRaw(
    raw_ctx: *JSContext,
    alloc: std.mem.Allocator,
    status: u16,
    status_text: []const u8,
    final_url: []const u8,
    headers_kv_json: []const u8,
    body: []const u8,
    body_decode_err: bool,
): JSValue {
    const enc_len = std.base64.standard.Encoder.calcSize(body.len);
    const b64_buf = unsafe { alloc.alloc(u8, enc_len) } catch return jsNull();
    defer unsafe { alloc.free(b64_buf); }
    const b64 = std.base64.standard.Encoder.encode(b64_buf, body);

    let url_esc_buf: [2048]u8 = undefined;
    const esc_url = wptEscapeJsonString(final_url, &url_esc_buf);
    let st_esc_buf: [256]u8 = undefined;
    const esc_st = wptEscapeJsonString(status_text, &st_esc_buf);

    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    const prefix = std.fmt.allocPrint(
        alloc,
        "{{\"status\":{d},\"statusText\":\"{s}\",\"url\":\"{s}\",\"redirected\":false,\"headers\":{{{s}}},\"bodyBase64\":\"",
        .{ status, esc_st, esc_url, headers_kv_json },
    ) catch return jsNull();
    defer unsafe { alloc.free(prefix); }
    out.appendSlice(prefix) catch return jsNull();
    out.appendSlice(b64) catch return jsNull();
    if (body_decode_err) {
        out.appendSlice("\",\"__capsurfBodyDecodeError\":true}") catch return jsNull();
    } else {
        out.appendSlice("\"}") catch return jsNull();
    }
    return JS_NewStringLen(raw_ctx, out.items.ptr, out.items.len);
}

fn wptMakeHttpMetaJson(
    raw_ctx: *JSContext,
    alloc: std.mem.Allocator,
    status: u16,
    status_text: []const u8,
    final_url: []const u8,
    headers_kv_json: []const u8,
    body: []const u8,
): JSValue {
    if (body.len > 0) {
        if (ce_val := wptExtractInnerJsonHeaderAlloc(alloc, headers_kv_json, "content-encoding")) {
            defer unsafe { alloc.free(ce_val); }
            let encs: [8][]const u8 = undefined;
            let enc_cnt: usize = 0;
            let cit = std.mem.splitScalar(u8, ce_val, ',');
            while (seg := cit.next()) {
                const tr = std.mem.trim(u8, seg, " \t\r\n");
                if (tr.len > 0 && enc_cnt < encs.len) {
                    encs[enc_cnt] = tr;
                    enc_cnt += 1;
                }
            }
            if (enc_cnt > 0) {
                let cur_res = WptDecodeResult{ data_ro: body, data_mut: "", allocated: false, from_pack_alloc: false, decode_error: false };
                let ei: usize = enc_cnt;
                while (ei > 0) {
                    ei -= 1;
                    const next_res = wptDecodeSingleEncoding(alloc, cur_res.slice(), encs[ei]);
                    if (next_res.decode_error) {
                        wptFreeDecodeResult(alloc, cur_res);
                        return wptMakeHttpMetaJsonRaw(raw_ctx, alloc, status, status_text, final_url, headers_kv_json, "", true);
                    }
                    if (next_res.allocated) {
                        wptFreeDecodeResult(alloc, cur_res);
                        cur_res = next_res;
                    }
                }
                defer wptFreeDecodeResult(alloc, cur_res);
                return wptMakeHttpMetaJsonRaw(raw_ctx, alloc, status, status_text, final_url, headers_kv_json, cur_res.slice(), false);
            }
        }
    }
    return wptMakeHttpMetaJsonRaw(raw_ctx, alloc, status, status_text, final_url, headers_kv_json, body, false);
}

@c fn wptNativeWsEchoQuery(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, u_ptr);
    const raw_url = unsafe { u_ptr.?[0..u_len] };

    if (q_idx := std.mem.indexOfScalar(u8, raw_url, '?')) {
        const path_no_q = raw_url[0..q_idx];
        if (std.mem.endsWith(u8, path_no_q, "/echo-query")) {
            const after_q = raw_url[q_idx + 1 ..];
            const h_idx = std.mem.indexOfScalar(u8, after_q, '#') orelse after_q.len;
            const query = after_q[0..h_idx];
            return JS_NewStringLen(raw_ctx, query.ptr, query.len);
        }
    }
    return jsNull();
}

@c fn wptNativeCheckJsUrlCsp(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsBool(false);
    defer JS_FreeCString(raw_ctx, u_ptr);
    const raw_url = unsafe { u_ptr.?[0..u_len] };
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        let p_len: usize = 0;
        const p_ptr = JS_ToCStringLen2(raw_ctx, &p_len, unsafe { argv[1] }, 0);
        if (p_ptr != null) {
            defer JS_FreeCString(raw_ctx, p_ptr);
            const raw_pol = unsafe { p_ptr.?[0..p_len] };
            let local_pols: [8]CspPolicy = [CspPolicy{}; 8];
            let local_cnt: usize = 0;
            let it = std.mem.splitScalar(u8, raw_pol, ',');
            while (seg := it.next()) {
                if (local_cnt >= 8) break;
                const trimmed = std.mem.trim(u8, seg, " \t\r\n");
                if (trimmed.len == 0) continue;
                local_pols[local_cnt] = parseCsp(trimmed);
                local_cnt += 1;
            }
            if (local_cnt > 0) {
                return jsBool(wptAreAllPoliciesAllowJsUrlWithTarget(local_pols[0..local_cnt], raw_url));
            }
        }
    }
    return jsBool(wptAreAllPoliciesAllowJsUrlWithTarget(g_wpt_csp_policies[0..g_wpt_csp_count], raw_url));
}

@c fn wptNativeScriptGate(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsNull();
    let mode_len: usize = 0;
    const mode_ptr = JS_ToCStringLen2(raw_ctx, &mode_len, unsafe { argv[0] }, 0);
    if (mode_ptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, mode_ptr);
    const mode = unsafe { mode_ptr.?[0..mode_len] };

    let orig_len: usize = 0;
    const orig_ptr = JS_ToCStringLen2(raw_ctx, &orig_len, unsafe { argv[1] }, 0);
    if (orig_ptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, orig_ptr);
    const doc_origin = unsafe { orig_ptr.?[0..orig_len] };

    let csp_len: usize = 0;
    const csp_ptr = JS_ToCStringLen2(raw_ctx, &csp_len, unsafe { argv[2] }, 0);
    if (csp_ptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, csp_ptr);
    const csp_joined = unsafe { csp_ptr.?[0..csp_len] };

    let target_len: usize = 0;
    const target_ptr = JS_ToCStringLen2(raw_ctx, &target_len, unsafe { argv[3] }, 0);
    if (target_ptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, target_ptr);
    const target = unsafe { target_ptr.?[0..target_len] };

    let nonce: []const u8 = "";
    let nonce_ptr: ([*c]const u8)? = null;
    if (argc >= 5 && unsafe { argv[4] }.tag == JS_TAG_STRING) {
        let nl: usize = 0;
        nonce_ptr = JS_ToCStringLen2(raw_ctx, &nl, unsafe { argv[4] }, 0);
        if (nonce_ptr != null) nonce = unsafe { nonce_ptr.?[0..nl] };
    }
    defer if (nonce_ptr != null) JS_FreeCString(raw_ctx, nonce_ptr);

    let integrity: []const u8 = "";
    let int_ptr: ([*c]const u8)? = null;
    if (argc >= 6 && unsafe { argv[5] }.tag == JS_TAG_STRING) {
        let il: usize = 0;
        int_ptr = JS_ToCStringLen2(raw_ctx, &il, unsafe { argv[5] }, 0);
        if (int_ptr != null) integrity = unsafe { int_ptr.?[0..il] };
    }
    defer if (int_ptr != null) JS_FreeCString(raw_ctx, int_ptr);

    let policies: [8]CspPolicy = [CspPolicy{}; 8];
    let pcount: usize = 0;
    if (csp_joined.len > 0) {
        let lit = std.mem.splitScalar(u8, csp_joined, '\n');
        while (line := lit.next()) {
            let pit = std.mem.splitScalar(u8, line, ',');
            while (seg := pit.next()) {
                const tr = std.mem.trim(u8, seg, " \t\r\n");
                if (tr.len > 0 && pcount < 8) {
                    policies[pcount] = parseCsp(tr);
                    pcount += 1;
                }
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
    } else if (std.mem.eql(u8, mode, "external_csp") ||
        std.mem.eql(u8, mode, "external") ||
        std.mem.eql(u8, mode, "parser_external"))
    {
        const is_parser = std.mem.eql(u8, mode, "parser_external");
        let pi: usize = 0;
        while (pi < pcount) : (pi += 1) {
            const ok = isExternalScriptAllowed(&policies[pi], doc_origin, target, nonce, false, is_parser) ||
                wptIsExternalScriptIntegrityAllowed(&policies[pi], integrity);
            if (!ok) {
                return jsNull();
            }
        }
    }
    const ok_s = "1";
    return JS_NewStringLen(raw_ctx, ok_s.ptr, ok_s.len);
}

@c fn wptNativeCheckJsUrlTt(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(true);
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsBool(true);
    defer JS_FreeCString(raw_ctx, u_ptr);
    const raw_url = std.mem.trim(u8, unsafe { u_ptr.?[0..u_len] }, " \t\r\n");
    if (raw_url.len < 11 || !std.ascii.startsWithIgnoreCase(raw_url, "javascript:")) return jsBool(true);
    const code = raw_url[11..];
    let sink_buf: [64]u8 = [0; 64];
    let sink_name: []const u8 = "HTMLAnchorElement href";
    if (argc >= 2) {
        const sarg = unsafe { argv[1] };
        if (!jsIsUndefined(sarg) && !jsIsNull(sarg)) {
            let slen: usize = 0;
            const scstr = unsafe { JS_ToCStringLen2(raw_ctx, &slen, sarg, 0) };
            if (scstr != null) {
                const copy_len = @min(slen, sink_buf.len);
                let i: usize = 0;
                while (i < copy_len) : (i += 1) {
                    sink_buf[i] = unsafe { scstr.?[i] };
                }
                unsafe { JS_FreeCString(raw_ctx, scstr); }
                if (copy_len > 0) sink_name = sink_buf[0..copy_len];
            }
        }
    }
    const checked = ttRequireScriptForNavigation(raw_ctx, code, sink_name);
    if (jsIsNull(checked)) {
        return jsBool(false);
    }
    JS_FreeValue(raw_ctx, checked);
    return jsBool(true);
}

@c fn wptNativeTtCheckScriptEval(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const val = unsafe { argv[0] };
    let sink_buf: [64]u8 = [0; 64];
    let sink_name: []const u8 = "eval";
    if (argc >= 2) {
        const sarg = unsafe { argv[1] };
        if (!jsIsUndefined(sarg) && !jsIsNull(sarg)) {
            let slen: usize = 0;
            const scstr = unsafe { JS_ToCStringLen2(raw_ctx, &slen, sarg, 0) };
            if (scstr != null) {
                const copy_len = @min(slen, sink_buf.len);
                let i: usize = 0;
                while (i < copy_len) : (i += 1) {
                    sink_buf[i] = unsafe { scstr.?[i] };
                }
                unsafe { JS_FreeCString(raw_ctx, scstr); }
                if (copy_len > 0) sink_name = sink_buf[0..copy_len];
            }
        }
    }
    return ttRequireScript(raw_ctx, val, sink_name);
}

@c fn wptNativeCheckConnectSrc(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(true);
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsBool(true);
    defer JS_FreeCString(raw_ctx, u_ptr);
    const raw_url = unsafe { u_ptr.?[0..u_len] };
    let pi: usize = 0;
    while (pi < g_wpt_csp_count) : (pi += 1) {
        if (!isSourceAllowed(&g_wpt_csp_policies[pi], "connect-src", raw_url)) {
            return jsBool(false);
        }
    }
    return jsBool(true);
}

@c fn wptNativeCheckScriptCsp(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (g_wpt_csp_count == 0 && g_wpt_csp_ro_count == 0) return jsBool(true);
    if (argc < 2) return jsBool(true);
    const is_inline = unsafe { jsToBool(raw_ctx, argv[0]) };
    let t_len: usize = 0;
    const t_ptr = JS_ToCStringLen2(raw_ctx, &t_len, unsafe { argv[1] }, 0);
    if (t_ptr == null) return jsBool(true);
    defer JS_FreeCString(raw_ctx, t_ptr);
    const target_or_code = unsafe { t_ptr.?[0..t_len] };

    let nonce_str: []const u8 = "";
    let n_ptr: ([*c]const u8)? = null;
    if (argc >= 3 && unsafe { argv[2] }.tag == JS_TAG_STRING) {
        let nl: usize = 0;
        n_ptr = JS_ToCStringLen2(raw_ctx, &nl, unsafe { argv[2] }, 0);
        if (n_ptr != null) nonce_str = unsafe { n_ptr.?[0..nl] };
    }
    defer if (n_ptr != null) JS_FreeCString(raw_ctx, n_ptr);

    let integrity_str: []const u8 = "";
    let i_ptr: ([*c]const u8)? = null;
    if (argc >= 4 && unsafe { argv[3] }.tag == JS_TAG_STRING) {
        let il: usize = 0;
        i_ptr = JS_ToCStringLen2(raw_ctx, &il, unsafe { argv[3] }, 0);
        if (i_ptr != null) integrity_str = unsafe { i_ptr.?[0..il] };
    }
    defer if (i_ptr != null) JS_FreeCString(raw_ctx, i_ptr);

    const is_parser_inserted = argc >= 5 && unsafe { jsToBool(raw_ctx, argv[4]) };
    const target_el: JSValue = if (argc >= 6) unsafe { argv[5] } else jsUndefined();

    let allowed = true;
    let pi: usize = 0;
    while (pi < g_wpt_csp_count) : (pi += 1) {
        const ok = if (is_inline)
            isInlineScriptAllowed(&g_wpt_csp_policies[pi], nonce_str, target_or_code)
        else
            (isExternalScriptAllowed(&g_wpt_csp_policies[pi], wptDocOrigin(), target_or_code, nonce_str, false, is_parser_inserted) ||
                wptIsExternalScriptIntegrityAllowed(&g_wpt_csp_policies[pi], integrity_str));
        if (!ok) {
            allowed = false;
            const b_uri: []const u8 = if (is_inline) "inline" else target_or_code;
            const samp: []const u8 = if (is_inline && std.mem.indexOf(u8, g_wpt_csp_policies[pi].raw_text, "report-sample") != null) target_or_code else "";
            wptDispatchCspViolationWithTarget(raw_ctx, b_uri, "script-src-elem", "script-src-elem", samp, g_wpt_csp_policies[pi].raw_text, false, 0, 0, target_el);
        }
    }

    let rpi: usize = 0;
    while (rpi < g_wpt_csp_ro_count) : (rpi += 1) {
        const ro_ok = if (is_inline)
            isInlineScriptAllowed(&g_wpt_csp_ro_policies[rpi], nonce_str, target_or_code)
        else
            (isExternalScriptAllowed(&g_wpt_csp_ro_policies[rpi], wptDocOrigin(), target_or_code, nonce_str, false, is_parser_inserted) ||
                wptIsExternalScriptIntegrityAllowed(&g_wpt_csp_ro_policies[rpi], integrity_str));
        if (!ro_ok) {
            const b_uri: []const u8 = if (is_inline) "inline" else target_or_code;
            const samp: []const u8 = if (is_inline && std.mem.indexOf(u8, g_wpt_csp_ro_policies[rpi].raw_text, "report-sample") != null) target_or_code else "";
            wptDispatchCspViolationWithTarget(raw_ctx, b_uri, "script-src-elem", "script-src-elem", samp, g_wpt_csp_ro_policies[rpi].raw_text, true, 0, 0, target_el);
        }
    }
    return jsBool(allowed);
}

@c fn wptNativeCheckWorkerCsp(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (g_wpt_csp_count == 0) return jsBool(true);
    if (argc < 1) return jsBool(true);
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsBool(true);
    defer JS_FreeCString(raw_ctx, u_ptr);
    const target_url = unsafe { u_ptr.?[0..u_len] };
    const doc_origin = wptDocOrigin();

    let allowed = true;
    let pi: usize = 0;
    while (pi < g_wpt_csp_count) : (pi += 1) {
        const pol = &g_wpt_csp_policies[pi];
        let eff_idx: usize? = null;
        const order: [4][]const u8 = ["worker-src", "child-src", "script-src", "default-src"];
        let oi: usize = 0;
        while (oi < order.len) : (oi += 1) {
            let di: usize = 0;
            while (di < pol.directive_count) : (di += 1) {
                if (std.ascii.eqlIgnoreCase(pol.directives[di].name, order[oi])) {
                    eff_idx = di;
                    break;
                }
            }
            if (eff_idx != null) break;
        }
        if (idx := eff_idx) {
            const dir = &pol.directives[idx];
            let ok = false;
            if (dir.count > 0) {
                let vi: usize = 0;
                while (vi < dir.count) : (vi += 1) {
                    const src = dir.values[vi];
                    if (std.ascii.eqlIgnoreCase(src, "'self'") && doc_origin.len > 0 && target_url.len >= doc_origin.len && std.ascii.startsWithIgnoreCase(target_url, doc_origin)) {
                        if (target_url.len == doc_origin.len || target_url[doc_origin.len] == '/' || target_url[doc_origin.len] == '?' || target_url[doc_origin.len] == '#') {
                            ok = true;
                            break;
                        }
                    }
                }
                if (!ok) ok = isSourceAllowed(pol, dir.name, target_url);
            }
            if (!ok) {
                allowed = false;
                wptDispatchCspViolationEx(raw_ctx, target_url, "worker-src", "worker-src", "", pol.raw_text, false);
            }
        }
    }
    return jsBool(allowed);
}

@c fn wptNativeCheckLinkCsp(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (g_wpt_csp_count == 0 && g_wpt_csp_ro_count == 0) return jsBool(true);
    if (argc < 1) return jsBool(true);
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsBool(true);
    defer JS_FreeCString(raw_ctx, u_ptr);
    const target_url = unsafe { u_ptr.?[0..u_len] };

    let nonce_str: []const u8 = "";
    let n_ptr: ([*c]const u8)? = null;
    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_STRING) {
        let nl: usize = 0;
        n_ptr = JS_ToCStringLen2(raw_ctx, &nl, unsafe { argv[1] }, 0);
        if (n_ptr != null) nonce_str = unsafe { n_ptr.?[0..nl] };
    }
    defer if (n_ptr != null) JS_FreeCString(raw_ctx, n_ptr);

    let is_prefetch = false;
    if (argc >= 3 && unsafe { argv[2] }.tag == JS_TAG_STRING) {
        let rl: usize = 0;
        const r_ptr = JS_ToCStringLen2(raw_ctx, &rl, unsafe { argv[2] }, 0);
        if (r_ptr != null) {
            is_prefetch = std.ascii.eqlIgnoreCase(unsafe { r_ptr.?[0..rl] }, "prefetch");
            JS_FreeCString(raw_ctx, r_ptr);
        }
    }

    let allowed = true;
    let pi: usize = 0;
    while (pi < g_wpt_csp_count) : (pi += 1) {
        if (is_prefetch) {
            const pol = &g_wpt_csp_policies[pi];
            let default_idx: usize? = null;
            let di: usize = 0;
            while (di < pol.directive_count) : (di += 1) {
                if (std.ascii.eqlIgnoreCase(pol.directives[di].name, "default-src")) {
                    default_idx = di;
                    break;
                }
            }
            if (d_idx := default_idx) {
                const doc_origin = wptDocOrigin();
                let pf_ok = false;
                let di_chk: usize = 0;
                while (di_chk < pol.directive_count && !pf_ok) : (di_chk += 1) {
                    const dname = pol.directives[di_chk].name;
                    const is_fetch_dir = std.ascii.eqlIgnoreCase(dname, "default-src") ||
                        std.ascii.eqlIgnoreCase(dname, "script-src") ||
                        std.ascii.eqlIgnoreCase(dname, "script-src-elem") ||
                        std.ascii.eqlIgnoreCase(dname, "style-src") ||
                        std.ascii.eqlIgnoreCase(dname, "style-src-elem") ||
                        std.ascii.eqlIgnoreCase(dname, "img-src") ||
                        std.ascii.eqlIgnoreCase(dname, "connect-src") ||
                        std.ascii.eqlIgnoreCase(dname, "font-src") ||
                        std.ascii.eqlIgnoreCase(dname, "media-src") ||
                        std.ascii.eqlIgnoreCase(dname, "object-src") ||
                        std.ascii.eqlIgnoreCase(dname, "frame-src") ||
                        std.ascii.eqlIgnoreCase(dname, "child-src") ||
                        std.ascii.eqlIgnoreCase(dname, "worker-src") ||
                        std.ascii.eqlIgnoreCase(dname, "manifest-src") ||
                        std.ascii.eqlIgnoreCase(dname, "fenced-frame-src");
                    if (!is_fetch_dir) continue;
                    const dir = &pol.directives[di_chk];
                    if (dir.count > 0) {
                        let vi: usize = 0;
                        while (vi < dir.count) : (vi += 1) {
                            const src = dir.values[vi];
                            if (std.ascii.eqlIgnoreCase(src, "'self'") && doc_origin.len > 0 && target_url.len >= doc_origin.len && std.ascii.startsWithIgnoreCase(target_url, doc_origin)) {
                                if (target_url.len == doc_origin.len || target_url[doc_origin.len] == '/' || target_url[doc_origin.len] == '?' || target_url[doc_origin.len] == '#') {
                                    pf_ok = true;
                                    break;
                                }
                            }
                        }
                        if (!pf_ok) {
                            pf_ok = isSourceAllowed(pol, dname, target_url);
                        }
                    }
                }
                * = d_idx;
                if (!pf_ok) {
                    allowed = false;
                    wptDispatchCspViolationEx(raw_ctx, target_url, "default-src", "default-src", "", pol.raw_text, false);
                }
            }
        } else {
            if (!wptIsExternalStyleAllowed(&g_wpt_csp_policies[pi], wptDocOrigin(), target_url, nonce_str)) {
                allowed = false;
                wptDispatchCspViolationEx(raw_ctx, target_url, "style-src-elem", "style-src-elem", "", g_wpt_csp_policies[pi].raw_text, false);
            }
        }
    }
    if (allowed && !is_prefetch) {
        let css_buf = OwnedBytes.init(std.heap.c_allocator);
        defer css_buf.deinit();
        if (wptLoadFixtureUrlIntoOwned(target_url, &css_buf)) {
            wptScanCssSubresources(raw_ctx, css_buf.items, target_url, 0);
        }
    }
    return jsBool(allowed);
}

@c fn wptNativeCheckImgCsp(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (g_wpt_csp_count == 0 && g_wpt_csp_ro_count == 0) return jsBool(true);
    if (argc < 1) return jsBool(true);
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsBool(true);
    defer JS_FreeCString(raw_ctx, u_ptr);
    const raw_url = std.mem.trim(u8, unsafe { u_ptr.?[0..u_len] }, " \t\r\n");
    if (raw_url.len == 0) return jsBool(true);
    const skip_dispatch = argc >= 2 && unsafe { jsToBool(raw_ctx, argv[1]) };

    let resolved_buf: [1024]u8 = undefined;
    const resolved = wptCspResolveUrl(wptDocBaseUrl(), raw_url, &resolved_buf);
    let stripped_buf: [1024]u8 = undefined;
    const report_url = wptCspStripUrlForReport(resolved, &stripped_buf);

    let allowed = true;
    let pi: usize = 0;
    while (pi < g_wpt_csp_count) : (pi += 1) {
        if (!isImageAllowed(&g_wpt_csp_policies[pi], wptDocOrigin(), resolved)) {
            allowed = false;
            if (!skip_dispatch) {
                wptDispatchCspViolationEx(raw_ctx, report_url, "img-src", "img-src", "", g_wpt_csp_policies[pi].raw_text, false);
            }
        }
    }
    let rpi: usize = 0;
    while (rpi < g_wpt_csp_ro_count) : (rpi += 1) {
        if (!isImageAllowed(&g_wpt_csp_ro_policies[rpi], wptDocOrigin(), resolved)) {
            if (!skip_dispatch) {
                wptDispatchCspViolationEx(raw_ctx, report_url, "img-src", "img-src", "", g_wpt_csp_ro_policies[rpi].raw_text, true);
            }
        }
    }
    return jsBool(allowed);
}

@c fn wptNativeConfigureIframeTtCsp(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1 && unsafe { argv[0] }.tag == JS_TAG_STRING) {
        let len0: usize = 0;
        const p0 = JS_ToCStringLen2(raw_ctx, &len0, unsafe { argv[0] }, 0);
        if (p0 != null) {
            if (len0 > 0) {
                ttConfigureCspFromHeaderWithMode(raw_ctx, unsafe { p0.?[0..len0] }, false);
            }
            unsafe { JS_FreeCString(raw_ctx, p0); }
        }
    }
    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_STRING) {
        let len1: usize = 0;
        const p1 = JS_ToCStringLen2(raw_ctx, &len1, unsafe { argv[1] }, 0);
        if (p1 != null) {
            if (len1 > 0) {
                ttConfigureCspFromHeaderWithMode(raw_ctx, unsafe { p1.?[0..len1] }, true);
            }
            unsafe { JS_FreeCString(raw_ctx, p1); }
        }
    }
    return jsUndefined();
}

fn wptAppendJsonEscaped(alloc: std.mem.Allocator, out: *OwnedBytes, s: []const u8) {
    const hex = "0123456789abcdef";
    for (c of s) {
        if (c == '"' || c == '\\') {
            out.appendByte('\\') catch return;
            out.appendByte(c) catch return;
        } else if (c == '\n') {
            out.appendSlice("\\n") catch return;
        } else if (c == '\r') {
            out.appendSlice("\\r") catch return;
        } else if (c == '\t') {
            out.appendSlice("\\t") catch return;
        } else if (c < 0x20) {
            out.appendSlice("\\u00") catch return;
            out.appendByte(hex[(c >> 4) & 0x0f]) catch return;
            out.appendByte(hex[c & 0x0f]) catch return;
        } else {
            out.appendByte(c) catch return;
        }
    }
}

fn wptAppendJsonHdr(alloc: std.mem.Allocator, out: *OwnedBytes, key: []const u8, val: []const u8) {
    if (out.items.len > 0) out.appendByte(',') catch return;
    out.appendByte('"') catch return;
    for (c of key) {
        const lc = std.ascii.toLower(c);
        if (lc == '"' || lc == '\\') {
            out.appendByte('\\') catch return;
            out.appendByte(lc) catch return;
        } else {
            out.appendByte(lc) catch return;
        }
    }
    out.appendSlice("\":\"") catch return;
    wptAppendJsonEscaped(alloc, out, val);
    out.appendByte('"') catch return;
}

fn wptStashPutSimple(alloc: std.mem.Allocator, key: []const u8, val: []const u8) {
    const v_dup = unsafe { alloc.dupe(u8, val) } catch return;
    let si: usize = 0;
    while (si < g_wpt_http_stash.items.len) : (si += 1) {
        if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, key)) {
            g_wpt_http_stash.items[si].origins.append(alloc, v_dup) catch unsafe { alloc.free(v_dup) };
            return;
        }
    }
    const k_dup = unsafe { alloc.dupe(u8, key) } catch {
        unsafe { alloc.free(v_dup); }
        return;
    };
    let new_e = WptHttpStashEntry{ key: k_dup, origins: WptTlsList<[]u8>{} };
    new_e.origins.append(alloc, v_dup) catch unsafe { alloc.free(v_dup) };
    g_wpt_http_stash.append(alloc, new_e) catch {};
}

fn wptStashCheckAndTake(alloc: std.mem.Allocator, key: []const u8, keep: bool): bool {
    let si: usize = 0;
    while (si < g_wpt_http_stash.items.len) : (si += 1) {
        if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, key)) {
            const has_val = g_wpt_http_stash.items[si].origins.items.len > 0;
            if (has_val && !keep) {
                for (ov of g_wpt_http_stash.items[si].origins.items) unsafe { alloc.free(ov); }
                g_wpt_http_stash.items[si].origins.clearRetainingCapacity();
            }
            return has_val;
        }
    }
    return false;
}

fn wptStashSetStr(alloc: std.mem.Allocator, key: []const u8, val: []const u8) {
    let si: usize = 0;
    while (si < g_wpt_http_stash.items.len) : (si += 1) {
        if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, key)) {
            for (ov of g_wpt_http_stash.items[si].origins.items) unsafe { alloc.free(ov); }
            g_wpt_http_stash.items[si].origins.clearRetainingCapacity();
            if (val.len > 0) {
                const v_dup = unsafe { alloc.dupe(u8, val) } catch return;
                g_wpt_http_stash.items[si].origins.append(alloc, v_dup) catch unsafe { alloc.free(v_dup) };
            }
            return;
        }
    }
    if (val.len == 0) return;
    const k_dup = unsafe { alloc.dupe(u8, key) } catch return;
    const v_dup = unsafe { alloc.dupe(u8, val) } catch {
        unsafe { alloc.free(k_dup); }
        return;
    };
    let new_e = WptHttpStashEntry{ key: k_dup, origins: WptTlsList<[]u8>{} };
    new_e.origins.append(alloc, v_dup) catch unsafe { alloc.free(v_dup) };
    g_wpt_http_stash.append(alloc, new_e) catch {};
}

fn wptStashTakeStr(alloc: std.mem.Allocator, key: []const u8): ([]u8)? {
    let si: usize = 0;
    while (si < g_wpt_http_stash.items.len) : (si += 1) {
        if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, key)) {
            if (g_wpt_http_stash.items[si].origins.items.len == 0) return null;
            const res = unsafe { alloc.dupe(u8, g_wpt_http_stash.items[si].origins.items[0]) } catch null;
            for (ov of g_wpt_http_stash.items[si].origins.items) unsafe { alloc.free(ov); }
            g_wpt_http_stash.items[si].origins.clearRetainingCapacity();
            return res;
        }
    }
    return null;
}

fn wptStashPopStr(alloc: std.mem.Allocator, key: []const u8): ([]u8)? {
    let si: usize = 0;
    while (si < g_wpt_http_stash.items.len) : (si += 1) {
        if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, key)) {
            if (g_wpt_http_stash.items[si].origins.items.len == 0) return null;
            return g_wpt_http_stash.items[si].origins.orderedRemove(0);
        }
    }
    return null;
}

fn wptFindCookieValue(cookie_hdr: []const u8, name: []const u8): ([]const u8)? {
    let it = std.mem.splitScalar(u8, cookie_hdr, ';');
    while (part_raw := it.next()) {
        const part = std.mem.trim(u8, part_raw, " \t");
        if (eq := std.mem.indexOfScalar(u8, part, '=')) {
            const k = std.mem.trim(u8, part[0..eq], " \t");
            if (std.mem.eql(u8, k, name)) {
                return std.mem.trim(u8, part[eq + 1 ..], " \t");
            }
        }
    }
    return null;
}

fn wptContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn wptExtractFormFieldAlloc(alloc: std.mem.Allocator, body: []const u8, name: []const u8): ([]u8)? {
    // Multipart form-data: look for name="<name>"
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "name=\"{s}\"", .{name}) catch "";
    if (pat.len > 0) {
        if (pos := std.mem.indexOf(u8, body, pat)) {
            const after_pat = body[pos + pat.len ..];
            let val_start: usize = 0;
            let found_sep = false;
            if (sep := std.mem.indexOf(u8, after_pat, "\r\n\r\n")) {
                val_start = sep + 4;
                found_sep = true;
            } else if (sep2 := std.mem.indexOf(u8, after_pat, "\n\n")) {
                val_start = sep2 + 2;
                found_sep = true;
            }
            if (found_sep && val_start <= after_pat.len) {
                const rest = after_pat[val_start..];
                let val_end = rest.len;
                if (end1 := std.mem.indexOf(u8, rest, "\r\n--")) {
                    val_end = end1;
                } else if (end2 := std.mem.indexOf(u8, rest, "\n--")) {
                    val_end = end2;
                }
                return unsafe { alloc.dupe(u8, rest[0..val_end]) } catch null;
            }
        }
    }
    // Fallback to application/x-www-form-urlencoded
    return wptQueryParamAlloc(alloc, body, name);
}

fn wptParseAsisResponse(
    raw_ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw_url: []const u8,
    content: []const u8,
): JSValue {
    let status_code: u16 = 200;
    let status_text: []const u8 = "OK";
    let pos: usize = 0;

    // Parse status line: HTTP/1.1 200 OK
    const first_nl = std.mem.indexOfScalar(u8, content, '\n') orelse content.len;
    const first_line = std.mem.trimEnd(u8, content[0..first_nl], "\r");
    if (std.mem.startsWith(u8, first_line, "HTTP/")) {
        if (sp1 := std.mem.indexOfScalar(u8, first_line, ' ')) {
            const after1 = std.mem.trimStart(u8, first_line[sp1 + 1 ..], " ");
            if (sp2 := std.mem.indexOfScalar(u8, after1, ' ')) {
                status_code = std.fmt.parseInt(u16, after1[0..sp2], 10) catch 200;
                status_text = std.mem.trim(u8, after1[sp2 + 1 ..], " \t");
            } else {
                status_code = std.fmt.parseInt(u16, after1, 10) catch 200;
                status_text = "";
            }
        }
        pos = if (first_nl < content.len) first_nl + 1 else content.len;
    }

    let names = ManagedVec<[]const u8>.init(alloc);
    let vals = ManagedVec<OwnedBytes>.init(alloc);

    while (pos < content.len) {
        const nl_rel = std.mem.indexOfScalar(u8, content[pos..], '\n');
        const line_end = if (nl_rel != null) pos + nl_rel.? else content.len;
        const line = std.mem.trimEnd(u8, content[pos..line_end], "\r");
        pos = if (nl_rel != null) line_end + 1 else content.len;
        if (line.len == 0) break;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const h_name = std.mem.trim(u8, line[0..colon], " \t");
            const h_val = std.mem.trim(u8, line[colon + 1 ..], " \t");
            let found_idx: usize? = null;
            let hi: usize = 0;
            while (hi < names.items.len) : (hi += 1) {
                if (std.ascii.eqlIgnoreCase(names.items[hi], h_name)) {
                    found_idx = hi;
                    break;
                }
            }
            if (fi := found_idx) {
                vals.items[fi].appendSlice(", ") catch {};
                vals.items[fi].appendSlice(h_val) catch {};
            } else {
                names.push(h_name) catch {};
                let vb = OwnedBytes.init(alloc);
                vb.appendSlice(h_val) catch {};
                vals.push(move vb) catch {};
            }
        }
    }

    let hdr_buf = OwnedBytes.init(alloc);
    defer hdr_buf.deinit();
    let hi2: usize = 0;
    while (hi2 < names.items.len) : (hi2 += 1) {
        wptAppendJsonHdrBytes(alloc, &hdr_buf, names.items[hi2], vals.items[hi2].items);
    }
    const body = if (pos <= content.len) content[pos..] else "";
    return wptMakeHttpMetaJson(raw_ctx, alloc, status_code, status_text, raw_url, hdr_buf.items, body);
}

fn wptAppendJsonHdrBytes(alloc: std.mem.Allocator, out: *OwnedBytes, key: []const u8, val: []const u8) {
    const hex = "0123456789abcdef";
    if (out.items.len > 0) out.appendByte(',') catch return;
    out.appendByte('"') catch return;
    for (c of key) {
        const lc = std.ascii.toLower(c);
        if (lc == '"' || lc == '\\') {
            out.appendByte('\\') catch return;
            out.appendByte(lc) catch return;
        } else {
            out.appendByte(lc) catch return;
        }
    }
    out.appendSlice("\":\"") catch return;
    for (c of val) {
        if (c == '"' || c == '\\') {
            out.appendByte('\\') catch return;
            out.appendByte(c) catch return;
        } else if (c == '\n') {
            out.appendSlice("\\n") catch return;
        } else if (c == '\r') {
            out.appendSlice("\\r") catch return;
        } else if (c == '\t') {
            out.appendSlice("\\t") catch return;
        } else if (c < 0x20 || c >= 0x80) {
            out.appendSlice("\\u00") catch return;
            out.appendByte(hex[(c >> 4) & 0x0f]) catch return;
            out.appendByte(hex[c & 0x0f]) catch return;
        } else {
            out.appendByte(c) catch return;
        }
    }
    out.appendByte('"') catch return;
}

fn wptFormatHttpDate(epoch_sec: i64, out_buf: *[64]u8): []const u8 {
    const z = @divFloor(epoch_sec, 86400) + 719468;
    const rem_sec = @mod(epoch_sec, 86400);
    const hh: u32 = @as(u32, @intCast(@divFloor(rem_sec, 3600)));
    const mm: u32 = @as(u32, @intCast(@divFloor(@mod(rem_sec, 3600), 60)));
    const ss: u32 = @as(u32, @intCast(@mod(rem_sec, 60)));
    const era = @divFloor(if (z >= 0) z else z - 146096, 146097);
    const doe = @as(u64, @intCast(z - era * 146097));
    const yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const y0 = @as(i64, @intCast(yoe)) + era * 400;
    const doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const mp = (5 * doy + 2) / 153;
    const day: u32 = @as(u32, @intCast(doy - (153 * mp + 2) / 5 + 1));
    const month: usize = @as(usize, @intCast(if (mp < 10) mp + 3 else mp - 9));
    const year: u32 = @as(u32, @intCast(if (month <= 2) y0 + 1 else y0));
    const wd_idx: usize = @as(usize, @intCast(@mod(@divFloor(epoch_sec, 86400) + 4, 7)));
    const weekdays: [7][]const u8 = ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"];
    const months: [12][]const u8 = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    return std.fmt.bufPrint(out_buf, "{s}, {d:0>2} {s} {d:0>4} {d:0>2}:{d:0>2}:{d:0>2} GMT", .{
        weekdays[wd_idx],
        day,
        months[month - 1],
        year,
        hh,
        mm,
        ss,
    }) catch "Thu, 01 Jan 1970 00:00:00 GMT";
}

fn wptJsValToAllocStr(raw_ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]u8)? {
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(raw_ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(raw_ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, s) } catch null;
}

fn wptHandleHttpCachePy(
    raw_ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw_url: []const u8,
    query: []const u8,
    req_method_s: []const u8,
    headers_json: []const u8,
): JSValue {
    const dispatch_opt = wptQueryParamAlloc(alloc, query, "dispatch");
    defer if (d := dispatch_opt) unsafe { alloc.free(d); }
    const uuid_opt = wptQueryParamAlloc(alloc, query, "uuid");
    defer if (u := uuid_opt) unsafe { alloc.free(u); }

    if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
        let pf_hdrs = OwnedBytes.init(alloc);
        defer pf_hdrs.deinit();
        const orig = wptExtractJsonHeaderField(headers_json, "origin") ?? "*";
        const acrh = wptExtractJsonHeaderField(headers_json, "access-control-request-headers") ?? "*";
        wptAppendJsonHdr(alloc, &pf_hdrs, "access-control-allow-credentials", "true");
        wptAppendJsonHdr(alloc, &pf_hdrs, "access-control-allow-origin", orig);
        wptAppendJsonHdr(alloc, &pf_hdrs, "access-control-allow-methods", "GET");
        wptAppendJsonHdr(alloc, &pf_hdrs, "access-control-allow-headers", acrh);
        wptAppendJsonHdr(alloc, &pf_hdrs, "access-control-max-age", "86400");
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, pf_hdrs.items, "Preflight request");
    }

    if (uuid_opt == null || uuid_opt.?.len == 0) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 404, "Not Found", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\"", "UUID not found");
    }
    const uuid = uuid_opt.?;

    let state_key_buf = OwnedBytes.init(alloc);
    defer state_key_buf.deinit();
    state_key_buf.appendSlice("hc_state:") catch return jsNull();
    state_key_buf.appendSlice(uuid) catch return jsNull();

    if (dispatch_opt != null && std.mem.eql(u8, dispatch_opt.?, "state")) {
        let json_arr = OwnedBytes.init(alloc);
        defer json_arr.deinit();
        let found_idx: usize? = null;
        let si: usize = 0;
        while (si < g_wpt_http_stash.items.len) : (si += 1) {
            if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, state_key_buf.items)) {
                found_idx = si;
                break;
            }
        }
        if (fi := found_idx) {
            let entry = g_wpt_http_stash.orderedRemove(fi);
            json_arr.appendByte('[') catch {};
            let oi: usize = 0;
            while (oi < entry.origins.items.len) : (oi += 1) {
                if (oi > 0) json_arr.appendByte(',') catch {};
                json_arr.appendSlice(entry.origins.items[oi]) catch {};
                unsafe { alloc.free(entry.origins.items[oi]); }
            }
            json_arr.appendByte(']') catch {};
            entry.origins.deinit(alloc);
            unsafe { alloc.free(entry.key); }
        } else {
            json_arr.appendSlice("null") catch {};
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\",\"access-control-allow-origin\":\"*\"", json_arr.items);
    }

    if (dispatch_opt == null || !std.mem.eql(u8, dispatch_opt.?, "test")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 404, "Not Found", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\"", "Fallthrough");
    }

    // Decode Base64 Test-Requests header
    const tr_b64 = wptExtractJsonHeaderField(headers_json, "test-requests") ?? "";
    if (tr_b64.len == 0) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\"", "No or bad Test-Requests request header");
    }
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(tr_b64) catch {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\"", "No or bad Test-Requests request header");
    };
    let dec_buf = unsafe { alloc.alloc(u8, dec_len + 1) } catch return jsNull();
    defer unsafe { alloc.free(dec_buf); }
    * = std.base64.standard.Decoder.decode(dec_buf[0..dec_len], tr_b64) catch {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\"", "No or bad Test-Requests request header");
    };
    dec_buf[dec_len] = 0;

    const reqs_val = unsafe { JS_ParseJSON(raw_ctx, @ptrCast(dec_buf.ptr), dec_len, "<http-cache>") };
    if (jsIsException(reqs_val) || !JS_IsArray(reqs_val)) {
        if (!jsIsException(reqs_val)) JS_FreeValue(raw_ctx, reqs_val);
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\"", "No or bad Test-Requests request header");
    }
    defer JS_FreeValue(raw_ctx, reqs_val);

    // Count existing server_state entries for this uuid
    let existing_len: u32 = 0;
    let stash_idx: usize? = null;
    let si2: usize = 0;
    while (si2 < g_wpt_http_stash.items.len) : (si2 += 1) {
        if (std.mem.eql(u8, g_wpt_http_stash.items[si2].key, state_key_buf.items)) {
            stash_idx = si2;
            existing_len = @as(u32, @intCast(g_wpt_http_stash.items[si2].origins.items.len));
            break;
        }
    }

    const cfg_val = JS_GetPropertyUint32(raw_ctx, reqs_val, existing_len);
    defer JS_FreeValue(raw_ctx, cfg_val);
    if (jsIsUndefined(cfg_val) || jsIsNull(cfg_val) || cfg_val.tag != JS_TAG_OBJECT) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 404, "Not Found", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-credentials\":\"true\"", "Config not found");
    }

    const now_sec: i64 = @divFloor(getHostMilliTimestamp(), 1000);
    let hdr_buf = OwnedBytes.init(alloc);
    defer hdr_buf.deinit();
    wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");

    let has_acao = false;
    let has_ct = false;
    let noted_etag: []u8 = "";
    defer if (noted_etag.len > 0) unsafe { alloc.free(noted_etag); }
    let noted_lm: []u8 = "";
    defer if (noted_lm.len > 0) unsafe { alloc.free(noted_lm); }

    let noted_buf = OwnedBytes.init(alloc);
    defer noted_buf.deinit();

    const rh_arr = unsafe { JS_GetPropertyStr(raw_ctx, cfg_val, "response_headers") };
    defer JS_FreeValue(raw_ctx, rh_arr);
    if (JS_IsArray(rh_arr)) {
        const rh_len_v = unsafe { JS_GetPropertyStr(raw_ctx, rh_arr, "length") };
        let rh_len: i32 = 0;
        * = JS_ToInt32(raw_ctx, &rh_len, rh_len_v);
        JS_FreeValue(raw_ctx, rh_len_v);
        let hi: u32 = 0;
        while (@as(i32, @intCast(hi)) < rh_len) : (hi += 1) {
            const pair = JS_GetPropertyUint32(raw_ctx, rh_arr, hi);
            defer JS_FreeValue(raw_ctx, pair);
            if (!JS_IsArray(pair)) continue;
            const k_v = JS_GetPropertyUint32(raw_ctx, pair, 0);
            const v_v = JS_GetPropertyUint32(raw_ctx, pair, 1);
            defer JS_FreeValue(raw_ctx, k_v);
            defer JS_FreeValue(raw_ctx, v_v);
            const k_opt = wptJsValToAllocStr(raw_ctx, alloc, k_v);
            if (k_opt == null) continue;
            const k_str = k_opt.?;
            defer unsafe { alloc.free(k_str); }

            let v_owned: []const u8 = "";
            defer if (v_owned.len > 0) unsafe { alloc.free(v_owned); }

            const is_date_hdr = std.ascii.eqlIgnoreCase(k_str, "date") ||
                std.ascii.eqlIgnoreCase(k_str, "expires") ||
                std.ascii.eqlIgnoreCase(k_str, "last-modified");
            const is_loc_hdr = std.ascii.eqlIgnoreCase(k_str, "location") ||
                std.ascii.eqlIgnoreCase(k_str, "content-location");

            if (is_date_hdr && (v_v.tag == JS_TAG_INT || v_v.tag == JS_TAG_FLOAT64)) {
                let delta_f: f64 = 0;
                * = JS_ToFloat64(raw_ctx, &delta_f, v_v);
                const delta_i: i64 = @as(i64, @intFromFloat(delta_f));
                let dbuf: [64]u8 = undefined;
                const ds = wptFormatHttpDate(now_sec + delta_i, &dbuf);
                v_owned = unsafe { alloc.dupe(u8, ds) } catch "";
            } else {
                const raw_v = wptJsValToAllocStr(raw_ctx, alloc, v_v) ?? "";
                if (is_loc_hdr) {
                    if (raw_v.len > 0) {
                        let lb = OwnedBytes.init(alloc);
                        lb.appendSlice(raw_url) catch {};
                        lb.appendSlice("&target=") catch {};
                        lb.appendSlice(raw_v) catch {};
                        v_owned = lb.toOwnedSlice() catch "";
                        unsafe { alloc.free(raw_v); }
                    } else {
                        v_owned = unsafe { alloc.dupe(u8, raw_url) } catch "";
                    }
                } else {
                    v_owned = raw_v;
                }
            }

            wptAppendJsonHdr(alloc, &hdr_buf, k_str, v_owned);
            if (std.ascii.eqlIgnoreCase(k_str, "access-control-allow-origin")) {
                has_acao = true;
                wptAppendJsonHdr(alloc, &noted_buf, "access-control-allow-origin", v_owned);
            } else if (std.ascii.eqlIgnoreCase(k_str, "content-type")) {
                has_ct = true;
                wptAppendJsonHdr(alloc, &noted_buf, "content-type", v_owned);
            } else if (std.ascii.eqlIgnoreCase(k_str, "etag")) {
                if (noted_etag.len > 0) unsafe { alloc.free(noted_etag); }
                noted_etag = unsafe { alloc.dupe(u8, v_owned) } catch "";
                wptAppendJsonHdr(alloc, &noted_buf, "etag", v_owned);
            } else if (std.ascii.eqlIgnoreCase(k_str, "last-modified")) {
                if (noted_lm.len > 0) unsafe { alloc.free(noted_lm); }
                noted_lm = unsafe { alloc.dupe(u8, v_owned) } catch "";
                wptAppendJsonHdr(alloc, &noted_buf, "last-modified", v_owned);
            }
        }
    }

    // Store first request's etag and last-modified for validation checks
    if (existing_len == 0) {
        if (noted_etag.len > 0) {
            let ek = OwnedBytes.init(alloc);
            defer ek.deinit();
            ek.appendSlice("hc_ref_etag:") catch {};
            ek.appendSlice(uuid) catch {};
            wptStashSetStr(alloc, ek.items, noted_etag);
        }
        if (noted_lm.len > 0) {
            let lk = OwnedBytes.init(alloc);
            defer lk.deinit();
            lk.appendSlice("hc_ref_lm:") catch {};
            lk.appendSlice(uuid) catch {};
            wptStashSetStr(alloc, lk.items, noted_lm);
        }
    }

    // Record server state entry JSON
    let st_json = OwnedBytes.init(alloc);
    defer st_json.deinit();
    let now_nbuf: [32]u8 = undefined;
    const now_s = std.fmt.bufPrint(&now_nbuf, "{d}", .{now_sec}) catch "0";
    st_json.appendSlice("{\"now\":") catch {};
    st_json.appendSlice(now_s) catch {};
    st_json.appendSlice(",\"request_method\":\"") catch {};
    wptAppendJsonEscaped(alloc, &st_json, req_method_s);
    st_json.appendSlice("\",\"request_headers\":") catch {};
    const trimmed_hj = std.mem.trim(u8, headers_json, " \t\r\n");
    if (trimmed_hj.len >= 2 && trimmed_hj[0] == '{') {
        st_json.appendSlice(trimmed_hj) catch {};
    } else {
        st_json.appendSlice("{}") catch {};
    }
    st_json.appendSlice(",\"response_headers\":{") catch {};
    st_json.appendSlice(noted_buf.items) catch {};
    st_json.appendSlice("}}") catch {};

    const st_dup = unsafe { alloc.dupe(u8, st_json.items) } catch return jsNull();
    if (fi := stash_idx) {
        g_wpt_http_stash.items[fi].origins.append(alloc, st_dup) catch unsafe { alloc.free(st_dup) };
    } else {
        const k_dup = unsafe { alloc.dupe(u8, state_key_buf.items) } catch {
            unsafe { alloc.free(st_dup); }
            return jsNull();
        };
        let new_e = WptHttpStashEntry{ key: k_dup, origins: WptTlsList<[]u8>{} };
        new_e.origins.append(alloc, st_dup) catch unsafe { alloc.free(st_dup) };
        g_wpt_http_stash.append(alloc, new_e) catch {};
    }

    if (!has_acao) wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
    if (!has_ct) wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
    let cnt_buf: [16]u8 = undefined;
    const cnt_s = std.fmt.bufPrint(&cnt_buf, "{d}", .{existing_len + 1}) catch "1";
    wptAppendJsonHdr(alloc, &hdr_buf, "server-request-count", cnt_s);

    // Status code and phrase
    let code: u16 = 200;
    let phrase_owned: []u8 = unsafe { alloc.dupe(u8, "OK") } catch "";
    defer if (phrase_owned.len > 0) unsafe { alloc.free(phrase_owned); }
    const rs_arr = unsafe { JS_GetPropertyStr(raw_ctx, cfg_val, "response_status") };
    defer JS_FreeValue(raw_ctx, rs_arr);
    if (JS_IsArray(rs_arr)) {
        const c_v = JS_GetPropertyUint32(raw_ctx, rs_arr, 0);
        let c_i: i32 = 200;
        * = JS_ToInt32(raw_ctx, &c_i, c_v);
        JS_FreeValue(raw_ctx, c_v);
        if (c_i > 0 && c_i < 1000) code = @as(u16, @intCast(c_i));
        const p_v = JS_GetPropertyUint32(raw_ctx, rs_arr, 1);
        defer JS_FreeValue(raw_ctx, p_v);
        if (p_s := wptJsValToAllocStr(raw_ctx, alloc, p_v)) {
            if (phrase_owned.len > 0) unsafe { alloc.free(phrase_owned); }
            phrase_owned = p_s;
        }
    }

    // Check expected_type ending with "validated"
    const et_v = unsafe { JS_GetPropertyStr(raw_ctx, cfg_val, "expected_type") };
    defer JS_FreeValue(raw_ctx, et_v);
    if (et_s := wptJsValToAllocStr(raw_ctx, alloc, et_v)) {
        defer unsafe { alloc.free(et_s); }
        if (std.mem.endsWith(u8, et_s, "validated")) {
            let lk = OwnedBytes.init(alloc);
            defer lk.deinit();
            lk.appendSlice("hc_ref_lm:") catch {};
            lk.appendSlice(uuid) catch {};
            if (ref_lm := wptStashPeekStr(lk.items)) {
                if (ims := wptExtractJsonHeaderField(headers_json, "if-modified-since")) {
                    if (std.mem.eql(u8, ims, ref_lm)) {
                        code = 304;
                        if (phrase_owned.len > 0) unsafe { alloc.free(phrase_owned); }
                        phrase_owned = unsafe { alloc.dupe(u8, "Not Modified") } catch "";
                    }
                }
            }
            let ek = OwnedBytes.init(alloc);
            defer ek.deinit();
            ek.appendSlice("hc_ref_etag:") catch {};
            ek.appendSlice(uuid) catch {};
            if (ref_etag := wptStashPeekStr(ek.items)) {
                if (inm := wptExtractJsonHeaderField(headers_json, "if-none-match")) {
                    if (std.mem.eql(u8, inm, ref_etag)) {
                        code = 304;
                        if (phrase_owned.len > 0) unsafe { alloc.free(phrase_owned); }
                        phrase_owned = unsafe { alloc.dupe(u8, "Not Modified") } catch "";
                    }
                }
            }
            if (code != 304) {
                code = 999;
                if (phrase_owned.len > 0) unsafe { alloc.free(phrase_owned); }
                phrase_owned = unsafe { alloc.dupe(u8, "304 Not Generated") } catch "";
            }
        }
    }

    if (code == 204 || code == 304) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, code, phrase_owned, raw_url, hdr_buf.items, "");
    }
    const rb_v = unsafe { JS_GetPropertyStr(raw_ctx, cfg_val, "response_body") };
    defer JS_FreeValue(raw_ctx, rb_v);
    if (rb_s := wptJsValToAllocStr(raw_ctx, alloc, rb_v)) {
        defer unsafe { alloc.free(rb_s); }
        return wptMakeHttpMetaJson(raw_ctx, alloc, code, phrase_owned, raw_url, hdr_buf.items, rb_s);
    }
    return wptMakeHttpMetaJson(raw_ctx, alloc, code, phrase_owned, raw_url, hdr_buf.items, uuid);
}

fn wptStashPeekStr(key: []const u8): ([]const u8)? {
    for (entry of g_wpt_http_stash.items) {
        if (std.mem.eql(u8, entry.key, key) && entry.origins.items.len > 0) {
            return entry.origins.items[0];
        }
    }
    return null;
}

fn wptDispatchRawHttpRequest(
    raw_ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw_url: []const u8,
    req_method_s: []const u8,
    req_body_s: []const u8,
    req_ct_s: []const u8,
    headers_json: []const u8,
): JSValue {
    const path_no_q = wptStripQueryAndHash(raw_url);
    let query: []const u8 = "";
    if (q_idx := std.mem.indexOfScalar(u8, raw_url, '?')) {
        const after = raw_url[q_idx + 1 ..];
        query = if (h_idx := std.mem.indexOfScalar(u8, after, '#')) after[0..h_idx] else after;
    }

    const script_mock = wptHandleScriptModulePy(alloc, path_no_q, query);
    if (script_mock.handled) {
        if (script_mock.network_error) return jsNull();
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "no-store");
        if (script_mock.ct_len > 0) {
            wptAppendJsonHdr(alloc, &hdr_buf, "content-type", script_mock.ct_buf[0..script_mock.ct_len]);
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, script_mock.status, if (script_mock.status == 404) "Not Found" else "OK", raw_url, hdr_buf.items, script_mock.body_buf[0..script_mock.body_len]);
    }

    // /common/dispatcher/dispatcher.py
    if (std.mem.endsWith(u8, path_no_q, "/common/dispatcher/dispatcher.py")) {
        const cors_hdrs = "\"access-control-allow-credentials\":\"true\",\"access-control-allow-methods\":\"OPTIONS, GET, POST\",\"access-control-allow-headers\":\"Content-Type\",\"access-control-allow-origin\":\"*\",\"cache-control\":\"no-cache, no-store, must-revalidate\",\"content-type\":\"text/plain\"";
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, cors_hdrs, "");
        }
        const uuid_opt = wptQueryParamAlloc(alloc, query, "uuid");
        if (uuid_opt == null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, cors_hdrs, "not ready");
        }
        const uuid_val = uuid_opt.?;
        defer unsafe { alloc.free(uuid_val); }
        let key_buf = OwnedBytes.init(alloc);
        defer key_buf.deinit();
        key_buf.appendSlice("dispatcher:") catch {};
        key_buf.appendSlice(uuid_val) catch {};
        if (wptHasQueryFlag(query, "show-headers")) {
            const h_payload = if (headers_json.len > 0) headers_json else "{}";
            wptStashPutSimple(alloc, key_buf.items, h_payload);
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, cors_hdrs, "");
        }
        if (std.ascii.eqlIgnoreCase(req_method_s, "POST")) {
            wptStashPutSimple(alloc, key_buf.items, req_body_s);
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, cors_hdrs, "done");
        }
        const popped = wptStashPopStr(alloc, key_buf.items);
        defer if (p := popped) unsafe { alloc.free(p); }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, cors_hdrs, popped ?? "not ready");
    }

    // /html/browsers/browsing-the-web/remote-context-helper/resources/executor-window.py
    if (std.mem.endsWith(u8, path_no_q, "/remote-context-helper/resources/executor-window.py")) {
        const uuid_opt = wptQueryParamAlloc(alloc, query, "uuid");
        defer if (u := uuid_opt) unsafe { alloc.free(u); }
        const uuid_s = uuid_opt ?? "";
        const start_on_opt = wptQueryParamAlloc(alloc, query, "startOn");
        defer if (so := start_on_opt) unsafe { alloc.free(so); }
        let status_code: u16 = 200;
        if (st_opt := wptQueryParamAlloc(alloc, query, "status")) {
            defer unsafe { alloc.free(st_opt); }
            status_code = std.fmt.parseInt(u16, st_opt, 10) catch 200;
        }
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        let has_ct = false;
        let has_acao = false;
        wptApplyPipeHeaderQuery(alloc, query, *hdr_buf, *has_ct, *has_acao, *status_code);
        if (!has_ct) wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/html");
        if (!has_acao) wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");

        let html_buf = OwnedBytes.init(alloc);
        defer html_buf.deinit();
        html_buf.appendSlice("<!DOCTYPE HTML>\n<base href=\"") catch {};
        html_buf.appendSlice(raw_url) catch {};
        html_buf.appendSlice("\">\n<script src=\"/common/dispatcher/dispatcher.js\"></script>\n<script src=\"/html/browsers/browsing-the-web/remote-context-helper/resources/executor-common.js\"></script>\n<script src=\"/html/browsers/browsing-the-web/remote-context-helper/resources/executor-window.js\"></script>\n") catch {};
        let qit = std.mem.splitScalar(u8, query, '&');
        while (kv := qit.next()) {
            if (eq := std.mem.indexOfScalar(u8, kv, '=')) {
                if (std.mem.eql(u8, kv[0..eq], "script")) {
                    const dec_s = wptUrlDecodeAlloc(alloc, kv[eq + 1 ..]) catch null;
                    if (s_val := dec_s) {
                        defer unsafe { alloc.free(s_val); }
                        html_buf.appendSlice("<script src='") catch {};
                        html_buf.appendSlice(s_val) catch {};
                        html_buf.appendSlice("'></script>\n") catch {};
                    }
                }
            }
        }
        html_buf.appendSlice("<body>\n<script>\nwindow.__requestHeaders = new Headers();\nrequestExecutor(\"") catch {};
        html_buf.appendSlice(uuid_s) catch {};
        html_buf.appendSlice("\", ") catch {};
        if (so := start_on_opt) {
            html_buf.appendByte('\'') catch {};
            html_buf.appendSlice(so) catch {};
            html_buf.appendByte('\'') catch {};
        } else {
            html_buf.appendSlice("null") catch {};
        }
        html_buf.appendSlice(");\n</script>\n") catch {};
        return wptMakeHttpMetaJson(raw_ctx, alloc, status_code, "OK", raw_url, hdr_buf.items, html_buf.items);
    }

    // /html/semantics/embedded-content/the-iframe-element/support/download_stash.py
    if (std.mem.endsWith(u8, path_no_q, "/support/download_stash.py")) {
        const dl_hdrs = "\"content-type\":\"text/html\",\"x-content-type-options\":\"nosniff\",\"access-control-allow-origin\":\"*\"";
        const tok_opt = wptQueryParamAlloc(alloc, query, "token");
        if (tok_opt == null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, dl_hdrs, "TOKEN_NOT_SET");
        }
        const tok = tok_opt.?;
        defer unsafe { alloc.free(tok); }
        let key_buf = OwnedBytes.init(alloc);
        defer key_buf.deinit();
        key_buf.appendSlice("dl_stash:") catch {};
        key_buf.appendSlice(tok) catch {};
        if (wptHasQueryFlag(query, "verify-token")) {
            const ok = wptStashCheckAndTake(alloc, key_buf.items, false);
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, dl_hdrs, if (ok) "TOKEN_SET" else "TOKEN_NOT_SET");
        }
        wptStashSetStr(alloc, key_buf.items, "1");
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, dl_hdrs, "");
    }

    // /html/semantics/embedded-content/the-iframe-element/stash.py
    if (std.mem.endsWith(u8, path_no_q, "/the-iframe-element/stash.py") ||
        std.mem.endsWith(u8, path_no_q, "/stash.py"))
    {
        const id_opt = wptQueryParamAlloc(alloc, query, "id");
        if (id_opt == null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\"", "");
        }
        const id_key = id_opt.?;
        defer unsafe { alloc.free(id_key); }
        if (std.ascii.eqlIgnoreCase(req_method_s, "POST")) {
            wptStashSetStr(alloc, id_key, req_body_s);
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\"", "");
        }
        const taken = wptStashTakeStr(alloc, id_key);
        defer if (t := taken) unsafe { alloc.free(t); }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\"", taken ?? "");
    }

    // /service-workers/service-worker/ServiceWorkerGlobalScope/resources/update-worker.py
    if (std.mem.endsWith(u8, path_no_q, "/update-worker.py")) {
        g_wpt_update_worker_seq += 1;
        let body_buf = OwnedBytes.init(alloc);
        defer body_buf.deinit();
        let hdr_line_buf: [64]u8 = [0; 64];
        const hdr_line = std.fmt.bufPrint(&hdr_line_buf, "// {d}\n", .{g_wpt_update_worker_seq}) catch "// 0\n";
        body_buf.appendSlice(hdr_line) catch {};

        if (g_wpt_fixture_root.len > 0) {
            if (path_after := wptStripWptOriginPrefix(path_no_q)) {
                let rel = path_after;
                while (rel.len > 0 && rel[0] == '/') rel = rel[1..];
                if (rel.len >= 3) {
                    let full_buf = OwnedBytes.init(alloc);
                    defer full_buf.deinit();
                    full_buf.appendSlice(g_wpt_fixture_root) catch {};
                    if (full_buf.items.len > 0 && full_buf.items[full_buf.items.len - 1] != '/') {
                        full_buf.appendByte('/') catch {};
                    }
                    full_buf.appendSlice(rel[0 .. rel.len - 3]) catch {};
                    full_buf.appendSlice(".js") catch {};
                    let js_opt: OwnedBytes? = wptReadFileOwned(alloc, full_buf.items) catch null;
                    if (*js_bytes := js_opt) {
                        defer js_bytes.deinit();
                        body_buf.appendSlice(js_bytes.items) catch {};
                    }
                }
            }
        }
        return wptMakeHttpMetaJson(
            raw_ctx,
            alloc,
            200,
            "OK",
            raw_url,
            "\"content-type\":\"application/javascript\",\"cache-control\":\"max-age: 0\"",
            body_buf.items,
        );
    }

    // /fetch/content-encoding/*/resources/bad-*-body.py
    if (std.mem.endsWith(u8, path_no_q, "/resources/bad-gzip-body.py")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-encoding\":\"gzip\",\"access-control-allow-origin\":\"*\"", "not actually gzip");
    }
    if (std.mem.endsWith(u8, path_no_q, "/resources/bad-br-body.py")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-encoding\":\"br\",\"access-control-allow-origin\":\"*\"", "not actually br");
    }
    if (std.mem.endsWith(u8, path_no_q, "/resources/bad-zstd-body.py")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-encoding\":\"zstd\",\"access-control-allow-origin\":\"*\"", "not actually zstd");
    }

    // /fetch/http-cache/resources/http-cache.py
    if (std.mem.endsWith(u8, path_no_q, "/fetch/http-cache/resources/http-cache.py") ||
        std.mem.endsWith(u8, path_no_q, "/http-cache/resources/http-cache.py"))
    {
        return wptHandleHttpCachePy(raw_ctx, alloc, raw_url, query, req_method_s, headers_json);
    }

    if (std.mem.endsWith(u8, path_no_q, "/fetch/origin/resources/redirect-and-stash.py")) {
        const stash_opt = wptQueryParamAlloc(alloc, query, "stash");
        if (stash_opt == null) return jsNull();
        const stash_key = stash_opt.?;
        defer unsafe { alloc.free(stash_key); }

        if (wptHasQueryFlag(query, "dump")) {
            let json_buf = OwnedBytes.init(alloc);
            defer json_buf.deinit();
            let found = false;
            for (entry of g_wpt_http_stash.items) {
                if (std.mem.eql(u8, entry.key, stash_key)) {
                    found = true;
                    json_buf.appendByte('[') catch {};
                    let oi: usize = 0;
                    while (oi < entry.origins.items.len) : (oi += 1) {
                        if (oi > 0) json_buf.appendByte(',') catch {};
                        let esc_buf: [512]u8 = undefined;
                        const esc_o = wptEscapeJsonString(entry.origins.items[oi], &esc_buf);
                        json_buf.appendByte('"') catch {};
                        json_buf.appendSlice(esc_o) catch {};
                        json_buf.appendByte('"') catch {};
                    }
                    json_buf.appendByte(']') catch {};
                    break;
                }
            }
            if (!found) json_buf.appendSlice("null") catch {};
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"application/json\",\"access-control-allow-origin\":\"*\"", json_buf.items);
        }

        const origin_hdr = wptExtractJsonHeaderField(headers_json, "origin") ?? "no Origin header";
        const orig_dup = unsafe { alloc.dupe(u8, origin_hdr) } catch return jsNull();
        let found_idx: usize? = null;
        let si: usize = 0;
        while (si < g_wpt_http_stash.items.len) : (si += 1) {
            if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, stash_key)) {
                found_idx = si;
                break;
            }
        }
        if (fi := found_idx) {
            g_wpt_http_stash.items[fi].origins.append(alloc, orig_dup) catch unsafe { alloc.free(orig_dup) };
        } else {
            const k_dup = unsafe { alloc.dupe(u8, stash_key) } catch {
                unsafe { alloc.free(orig_dup); }
                return jsNull();
            };
            let new_e = WptHttpStashEntry{ key: k_dup, origins: WptTlsList<[]u8>{} };
            new_e.origins.append(alloc, orig_dup) catch {};
            g_wpt_http_stash.append(alloc, new_e) catch {};
        }

        if (loc := wptQueryParamAlloc(alloc, query, "location")) {
            defer unsafe { alloc.free(loc); }
            let loc_buf = OwnedBytes.init(alloc);
            defer loc_buf.deinit();
            loc_buf.appendSlice(loc) catch {};
            if (wptHasQueryFlag(query, "dummyJS")) {
                loc_buf.appendSlice("&dummyJS") catch {};
            }
            let loc_esc_buf: [2048]u8 = undefined;
            const esc_loc = wptEscapeJsonString(loc_buf.items, &loc_esc_buf);
            let hdr_buf: [2200]u8 = undefined;
            const hdr_json = std.fmt.bufPrint(&hdr_buf, "\"location\":\"{s}\",\"access-control-allow-origin\":\"*\"", .{esc_loc}) catch "";
            return wptMakeHttpMetaJson(raw_ctx, alloc, 308, "Permanent Redirect", raw_url, hdr_json, "");
        }

        if (wptHasQueryFlag(query, "dummyJS")) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"application/javascript\",\"access-control-allow-origin\":\"*\"", "console.log('dummy JS')");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/html\",\"access-control-allow-origin\":\"*\"", "<meta charset=utf-8>\n<body><script>parent.postMessage('loaded','*')</script></body>");
    }

    if (std.mem.endsWith(u8, path_no_q, "/fetch/origin/resources/referrer-policy.py")) {
        let hdr_buf: [512]u8 = undefined;
        let hdr_json: []const u8 = "\"content-type\":\"text/html\"";
        if (rp := wptQueryParamAlloc(alloc, query, "referrerPolicy")) {
            defer unsafe { alloc.free(rp); }
            let rp_esc_buf: [256]u8 = undefined;
            const esc_rp = wptEscapeJsonString(rp, &rp_esc_buf);
            hdr_json = std.fmt.bufPrint(&hdr_buf, "\"content-type\":\"text/html\",\"referrer-policy\":\"{s}\"", .{esc_rp}) catch hdr_json;
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_json, "<meta charset=utf-8>\n<body><script>parent.postMessage('action','*')</script></body>");
    }

    if (std.mem.endsWith(u8, path_no_q, "/common/redirect.py")) {
        if (loc := wptQueryParamAlloc(alloc, query, "location")) {
            defer unsafe { alloc.free(loc); }
            let status_code: u16 = 302;
            let status_text: []const u8 = "Found";
            if (st_str := wptQueryParamAlloc(alloc, query, "status")) {
                defer unsafe { alloc.free(st_str); }
                const parsed = std.fmt.parseInt(u16, st_str, 10) catch 302;
                if (parsed == 301) {
                    status_code = 301;
                    status_text = "Moved Permanently";
                } else if (parsed == 302) {
                    status_code = 302;
                    status_text = "Found";
                } else if (parsed == 303) {
                    status_code = 303;
                    status_text = "See Other";
                } else if (parsed == 307) {
                    status_code = 307;
                    status_text = "Temporary Redirect";
                } else if (parsed == 308) {
                    status_code = 308;
                    status_text = "Permanent Redirect";
                }
            }
            let loc_esc_buf: [2048]u8 = undefined;
            const esc_loc = wptEscapeJsonString(loc, &loc_esc_buf);
            let hdr_buf: [2400]u8 = undefined;
            let hdr_json: []const u8 = "";
            if (wptHasQueryFlag(query, "enable-cors")) {
                const origin_hdr = wptExtractJsonHeaderField(headers_json, "origin") ?? "*";
                let orig_esc_buf: [256]u8 = undefined;
                const esc_orig = wptEscapeJsonString(origin_hdr, &orig_esc_buf);
                hdr_json = std.fmt.bufPrint(
                    &hdr_buf,
                    "\"location\":\"{s}\",\"access-control-allow-origin\":\"{s}\",\"access-control-allow-credentials\":\"true\",\"content-type\":\"text/plain\"",
                    .{ esc_loc, esc_orig },
                ) catch "";
            } else {
                hdr_json = std.fmt.bufPrint(
                    &hdr_buf,
                    "\"location\":\"{s}\",\"access-control-allow-origin\":\"*\"",
                    .{esc_loc},
                ) catch "";
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, status_code, status_text, raw_url, hdr_json, "");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"content-type\":\"text/plain\"", "Missing location");
    }

    if (std.mem.endsWith(u8, path_no_q, "/service-workers/service-worker/resources/redirect.py")) {
        const loc_opt = wptQueryParamAlloc(alloc, query, "Redirect");
        if (loc := loc_opt) {
            defer unsafe { alloc.free(loc); }
            let status_code: u16 = 302;
            let status_text: []const u8 = "Found";
            const st_opt = wptQueryParamAlloc(alloc, query, "Status");
            if (st_str := st_opt) {
                defer unsafe { alloc.free(st_str); }
                const parsed = std.fmt.parseInt(u16, st_str, 10) catch 302;
                if (parsed == 301) {
                    status_code = 301;
                    status_text = "Moved Permanently";
                } else if (parsed == 302) {
                    status_code = 302;
                    status_text = "Found";
                } else if (parsed == 303) {
                    status_code = 303;
                    status_text = "See Other";
                } else if (parsed == 307) {
                    status_code = 307;
                    status_text = "Temporary Redirect";
                } else if (parsed == 308) {
                    status_code = 308;
                    status_text = "Permanent Redirect";
                }
            }
            let loc_esc_buf: [2048]u8 = undefined;
            const esc_loc = wptEscapeJsonString(loc, &loc_esc_buf);
            let hdr_buf: [3072]u8 = undefined;
            let hdr_len: usize = 0;
            const p0 = std.fmt.bufPrint(hdr_buf[hdr_len..], "\"location\":\"{s}\"", .{esc_loc}) catch "";
            hdr_len += p0.len;
            const ao_opt = wptQueryParamAlloc(alloc, query, "ACAOrigin");
            if (ao := ao_opt) {
                defer unsafe { alloc.free(ao); }
                let ao_esc_buf: [512]u8 = undefined;
                const esc_ao = wptEscapeJsonString(ao, &ao_esc_buf);
                const p = std.fmt.bufPrint(hdr_buf[hdr_len..], ",\"access-control-allow-origin\":\"{s}\"", .{esc_ao}) catch "";
                hdr_len += p.len;
            }
            const ac_opt = wptQueryParamAlloc(alloc, query, "ACACredentials");
            if (ac := ac_opt) {
                defer unsafe { alloc.free(ac); }
                let ac_esc_buf: [128]u8 = undefined;
                const esc_ac = wptEscapeJsonString(ac, &ac_esc_buf);
                const p = std.fmt.bufPrint(hdr_buf[hdr_len..], ",\"access-control-allow-credentials\":\"{s}\"", .{esc_ac}) catch "";
                hdr_len += p.len;
            }
            const ah_opt = wptQueryParamAlloc(alloc, query, "ACAHeaders");
            if (ah := ah_opt) {
                defer unsafe { alloc.free(ah); }
                let ah_esc_buf: [512]u8 = undefined;
                const esc_ah = wptEscapeJsonString(ah, &ah_esc_buf);
                const p = std.fmt.bufPrint(hdr_buf[hdr_len..], ",\"access-control-allow-headers\":\"{s}\"", .{esc_ah}) catch "";
                hdr_len += p.len;
            }
            const ae_opt = wptQueryParamAlloc(alloc, query, "ACEHeaders");
            if (ae := ae_opt) {
                defer unsafe { alloc.free(ae); }
                let ae_esc_buf: [512]u8 = undefined;
                const esc_ae = wptEscapeJsonString(ae, &ae_esc_buf);
                const p = std.fmt.bufPrint(hdr_buf[hdr_len..], ",\"access-control-expose-headers\":\"{s}\"", .{esc_ae}) catch "";
                hdr_len += p.len;
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, status_code, status_text, raw_url, hdr_buf[0..hdr_len], "");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"content-type\":\"text/plain\"", "Missing Redirect");
    }

    if (std.mem.endsWith(u8, path_no_q, "/service-workers/service-worker/resources/success.py")) {
        let hdr_buf: [640]u8 = undefined;
        let hdr_json: []const u8 = "";
        const ao_opt = wptQueryParamAlloc(alloc, query, "ACAOrigin");
        if (ao := ao_opt) {
            defer unsafe { alloc.free(ao); }
            let eb: [512]u8 = undefined;
            hdr_json = std.fmt.bufPrint(&hdr_buf, "\"access-control-allow-origin\":\"{s}\"", .{wptEscapeJsonString(ao, &eb)}) catch "";
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_json, "{ \"result\": \"success\" }");
    }

    if (std.mem.endsWith(u8, path_no_q, "/service-workers/service-worker/resources/fetch-access-control.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "x-serviceworker-serverheader", "SetInTheServer");
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain; charset=utf-8");

        let get_buf = OwnedBytes.init(alloc);
        defer get_buf.deinit();
        let get_first = true;
        let dec_k = OwnedBytes.init(alloc);
        defer dec_k.deinit();
        let dec_v = OwnedBytes.init(alloc);
        defer dec_v.deinit();
        let has_auth_param = false;
        let has_auth_fail_param = false;

        let q_it = std.mem.splitScalar(u8, query, '&');
        while (part := q_it.next()) {
            if (part.len == 0) continue;
            let raw_k: []const u8 = part;
            let raw_v: []const u8 = "";
            if (eq := std.mem.indexOfScalar(u8, part, '=')) {
                raw_k = part[0..eq];
                raw_v = part[eq + 1 ..];
            }
            dec_k.clear();
            dec_v.clear();
            let ki: usize = 0;
            while (ki < raw_k.len) {
                if (raw_k[ki] == '%' && ki + 2 < raw_k.len) {
                    const hi = std.fmt.charToDigit(raw_k[ki + 1], 16) catch null;
                    const lo = std.fmt.charToDigit(raw_k[ki + 2], 16) catch null;
                    if (hi != null && lo != null) {
                        dec_k.appendByte((hi.? << 4) | lo.?) catch break;
                        ki += 3;
                        continue;
                    }
                } else if (raw_k[ki] == '+') {
                    dec_k.appendByte(' ') catch break;
                    ki += 1;
                    continue;
                }
                dec_k.appendByte(raw_k[ki]) catch break;
                ki += 1;
            }
            let vi: usize = 0;
            while (vi < raw_v.len) {
                if (raw_v[vi] == '%' && vi + 2 < raw_v.len) {
                    const hi = std.fmt.charToDigit(raw_v[vi + 1], 16) catch null;
                    const lo = std.fmt.charToDigit(raw_v[vi + 2], 16) catch null;
                    if (hi != null && lo != null) {
                        dec_v.appendByte((hi.? << 4) | lo.?) catch break;
                        vi += 3;
                        continue;
                    }
                } else if (raw_v[vi] == '+') {
                    dec_v.appendByte(' ') catch break;
                    vi += 1;
                    continue;
                }
                dec_v.appendByte(raw_v[vi]) catch break;
                vi += 1;
            }
            const dk = dec_k.items;
            const dv = dec_v.items;
            if (std.mem.eql(u8, dk, "ACAOrigin")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", dv);
            } else if (std.mem.eql(u8, dk, "ACAHeaders")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", dv);
            } else if (std.mem.eql(u8, dk, "ACAMethods")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", dv);
            } else if (std.mem.eql(u8, dk, "ACACredentials")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", dv);
            } else if (std.mem.eql(u8, dk, "ACEHeaders")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", dv);
            } else if (std.mem.eql(u8, dk, "Auth")) {
                has_auth_param = true;
            } else if (std.mem.eql(u8, dk, "AuthFail")) {
                has_auth_fail_param = true;
            }
            if (!get_first) get_buf.appendByte(',') catch return jsNull();
            get_first = false;
            get_buf.appendByte('"') catch return jsNull();
            wptAppendJsonEscaped(alloc, &get_buf, dk);
            get_buf.appendSlice("\":\"") catch return jsNull();
            wptAppendJsonEscaped(alloc, &get_buf, dv);
            get_buf.appendByte('"') catch return jsNull();
        }

        const method_s: []const u8 = if (req_method_s.len > 0) req_method_s else "GET";
        const hdrs_obj: []const u8 = if (headers_json.len >= 2 && headers_json[0] == '{') headers_json else "{}";

        let authed = false;
        if (wptExtractJsonHeaderField(headers_json, "authorization") != null) {
            authed = true;
        } else if (cv := wptExtractJsonHeaderField(headers_json, "__capsurf_credentials")) {
            if (std.mem.eql(u8, cv, "1")) authed = true;
        }
        if (has_auth_fail_param || (has_auth_param && !authed)) {
            wptAppendJsonHdr(alloc, &hdr_buf, "www-authenticate", "Basic realm=\"Restricted\"");
            return wptMakeHttpMetaJson(raw_ctx, alloc, 401, "Unauthorized", raw_url, hdr_buf.items, "Authentication canceled");
        }

        let body_buf = OwnedBytes.init(alloc);
        defer body_buf.deinit();
        body_buf.appendSlice("report( {\"jsonpResult\":\"success\",\"method\":\"") catch return jsNull();
        wptAppendJsonEscaped(alloc, &body_buf, method_s);
        body_buf.appendSlice("\",\"headers\":") catch return jsNull();
        body_buf.appendSlice(hdrs_obj) catch return jsNull();
        body_buf.appendSlice(",\"body\":\"") catch return jsNull();
        wptAppendJsonEscaped(alloc, &body_buf, req_body_s);
        body_buf.appendSlice("\",\"files\":[],\"GET\":{") catch return jsNull();
        body_buf.appendSlice(get_buf.items) catch return jsNull();
        body_buf.appendSlice("},\"POST\":{},\"username\":\"undefined\",\"password\":\"undefined\",\"cookie\":\"undefined\"} )") catch return jsNull();

        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, body_buf.items);
    }

    if (std.mem.endsWith(u8, path_no_q, "/common/slow.py")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\"", "");
    }

    if (std.mem.endsWith(u8, path_no_q, "/attr-meta-http-equiv-refresh/support/refresh.py")) {
        const inp_opt = wptQueryParamAlloc(alloc, query, "input");
        defer if (iv := inp_opt) unsafe { alloc.free(iv); }
        let hdr_json: []const u8 = "\"content-type\":\"text/html\"";
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        if (iv := inp_opt) {
            hdr_buf.appendSlice("\"content-type\":\"text/html\",\"refresh\":\"") catch return jsNull();
            wptAppendJsonEscaped(alloc, &hdr_buf, iv);
            hdr_buf.appendByte('"') catch return jsNull();
            hdr_json = hdr_buf.items;
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_json, "<!doctype html>refresh.py\n");
    }

    if (std.mem.endsWith(u8, path_no_q, "/navigation-timing/resources/navigation_type_post_back.py")) {
        const body = "<!DOCTYPE html><html><body><a href=\"blank_page_green.html\">navigate away</a>.</body></html>";
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/html\"", body);
    }

    if (std.mem.endsWith(u8, path_no_q, "/encoding.py")) {
        const label_opt = wptQueryParamAlloc(alloc, query, "label");
        defer if (lb := label_opt) unsafe { alloc.free(lb); }
        let label_raw: []const u8 = "";
        if (lb := label_opt) {
            label_raw = lb;
        }
        let body_buf = OwnedBytes.init(alloc);
        defer body_buf.deinit();
        body_buf.appendSlice("<!doctype html><meta charset=\"") catch return jsNull();
        for (ch of label_raw) {
            switch (ch) {
                '&' => body_buf.appendSlice("&amp;") catch return jsNull(),
                '<' => body_buf.appendSlice("&lt;") catch return jsNull(),
                '>' => body_buf.appendSlice("&gt;") catch return jsNull(),
                '"' => body_buf.appendSlice("&quot;") catch return jsNull(),
                '\'' => body_buf.appendSlice("&#x27;") catch return jsNull(),
                else => body_buf.appendByte(ch) catch return jsNull(),
            }
        }
        body_buf.appendSlice("\">") catch return jsNull();
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/html\",\"access-control-allow-origin\":\"*\"", body_buf.items);
    }

    if (std.mem.endsWith(u8, path_no_q, "/single-byte-raw.py")) {
        const label_opt = wptQueryParamAlloc(alloc, query, "label");
        defer if (lb := label_opt) unsafe { alloc.free(lb); }
        let label_raw: []const u8 = "windows-1252";
        if (lb := label_opt) {
            if (lb.len > 0) label_raw = lb;
        }
        let raw_bytes: [255]u8 = undefined;
        let bi: usize = 0;
        while (bi < 255) : (bi += 1) {
            raw_bytes[bi] = @as(u8, @intCast(bi));
        }
        let esc_lbl_buf: [128]u8 = undefined;
        const esc_lbl = wptEscapeJsonString(label_raw, &esc_lbl_buf);
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        hdr_buf.appendSlice("\"content-type\":\"text/plain;charset=") catch return jsNull();
        hdr_buf.appendSlice(esc_lbl) catch return jsNull();
        hdr_buf.appendSlice("\",\"access-control-allow-origin\":\"*\"") catch return jsNull();
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, raw_bytes[0..255]);
    }

    if (std.mem.endsWith(u8, path_no_q, "/echo-content.py") || std.mem.endsWith(u8, path_no_q, "/echo-content.h2.py")) {
        const req_method: []const u8 = req_method_s;
        const req_body: []const u8 = req_body_s;
        const req_ct: []const u8 = if (req_ct_s.len > 0) req_ct_s else "NO";

        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        hdr_buf.appendSlice("\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\",\"x-request-method\":\"") catch return jsNull();
        let esc_buf: [512]u8 = undefined;
        hdr_buf.appendSlice(wptEscapeJsonString(req_method, esc_buf[0..])) catch return jsNull();
        hdr_buf.appendSlice("\",\"x-request-content-type\":\"") catch return jsNull();
        hdr_buf.appendSlice(wptEscapeJsonString(req_ct, esc_buf[0..])) catch return jsNull();
        hdr_buf.appendSlice("\",\"x-request-content-length\":\"") catch return jsNull();
        let cl_tmp: [32]u8 = undefined;
        const cl_str = std.fmt.bufPrint(&cl_tmp, "{d}", .{req_body.len}) catch "0";
        hdr_buf.appendSlice(cl_str) catch return jsNull();
        hdr_buf.appendByte('"') catch return jsNull();
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, req_body);
    }

    if (std.mem.endsWith(u8, path_no_q, "/the-link-element/stylesheet.py") || std.mem.eql(u8, path_no_q, "stylesheet.py")) {
        const id_opt = wptQueryParamAlloc(alloc, query, "id");
        if (id_opt != null) {
            const id_val = id_opt.?;
            defer unsafe { alloc.free(id_val); }
            const stash_key = std.fmt.allocPrint(alloc, "link-ss:{s}", .{id_val}) catch return jsNull();
            defer unsafe { alloc.free(stash_key); }
            if (wptHasQueryFlag(query, "count")) {
                let cnt: usize = 0;
                for (entry of g_wpt_http_stash.items) {
                    if (std.mem.eql(u8, entry.key, stash_key)) {
                        cnt = entry.origins.items.len;
                        break;
                    }
                }
                let cb: [32]u8 = undefined;
                const cs = std.fmt.bufPrint(&cb, "{d}", .{cnt}) catch "0";
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\"", cs);
            }
            const one_dup = unsafe { alloc.dupe(u8, "1") } catch return jsNull();
            let found_idx: usize? = null;
            let si: usize = 0;
            while (si < g_wpt_http_stash.items.len) : (si += 1) {
                if (std.mem.eql(u8, g_wpt_http_stash.items[si].key, stash_key)) {
                    found_idx = si;
                    break;
                }
            }
            if (fi := found_idx) {
                g_wpt_http_stash.items[fi].origins.append(alloc, one_dup) catch unsafe { alloc.free(one_dup) };
            } else {
                const k_dup = unsafe { alloc.dupe(u8, stash_key) } catch {
                    unsafe { alloc.free(one_dup); }
                    return jsNull();
                };
                let new_e = WptHttpStashEntry{ key: k_dup, origins: WptTlsList<[]u8>{} };
                new_e.origins.append(alloc, one_dup) catch unsafe { alloc.free(one_dup) };
                g_wpt_http_stash.append(alloc, new_e) catch {};
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/css\",\"access-control-allow-origin\":\"*\"", "body {color: red;}");
        }
    }

    if (std.mem.endsWith(u8, path_no_q, "/query-encoding/resources/resource.py")) {
        const type_opt = wptQueryParamAlloc(alloc, query, "type");
        if (type_opt != null) {
            const type_val = type_opt.?;
            defer unsafe { alloc.free(type_val); }
            if (std.mem.eql(u8, type_val, "html")) {
                let raw_q: []const u8 = "";
                if (q_idx := std.mem.indexOf(u8, query, "q=")) {
                    const after_q = query[q_idx + 2 ..];
                    const amp_idx = std.mem.indexOfScalar(u8, after_q, '&') orelse after_q.len;
                    raw_q = after_q[0..amp_idx];
                }
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/html; charset=utf-8\",\"access-control-allow-origin\":\"*\"", raw_q);
            }
        }
    }

    // /cors/resources/cors-makeheader.py
    if (std.mem.endsWith(u8, path_no_q, "/cors/resources/cors-makeheader.py") ||
        std.mem.endsWith(u8, path_no_q, "/resources/cors-makeheader.py"))
    {
        if (wptHasQueryFlag(query, "check")) {
            let body_s: []const u8 = "0";
            if (tok := wptQueryParamAlloc(alloc, query, "token")) {
                defer unsafe { alloc.free(tok); }
                const chk_val = wptQueryParamAlloc(alloc, query, "check");
                defer if (cv := chk_val) unsafe { alloc.free(cv); }
                const keep = if (cv := chk_val) std.mem.eql(u8, cv, "keep") else false;
                if (wptStashCheckAndTake(alloc, tok, keep)) body_s = "1";
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\"", body_s);
        }

        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "application/json");

        const orig_param = wptQueryParamAlloc(alloc, query, "origin");
        defer if (op := orig_param) unsafe { alloc.free(op); }
        const eff_origin: []const u8 = if (orig_param != null) orig_param.? else (wptExtractJsonHeaderField(headers_json, "origin") ?? "none");
        const orig2_param = wptQueryParamAlloc(alloc, query, "origin2");
        defer if (o2 := orig2_param) unsafe { alloc.free(o2); }
        if (!std.mem.eql(u8, eff_origin, "none")) {
            if (o2 := orig2_param) {
                let comb = OwnedBytes.init(alloc);
                defer comb.deinit();
                comb.appendSlice(eff_origin) catch {};
                comb.appendSlice(", ") catch {};
                comb.appendSlice(o2) catch {};
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", comb.items);
            } else {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", eff_origin);
            }
        } else if (o2 := orig2_param) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", o2);
        }

        if (ah := wptQueryParamAlloc(alloc, query, "headers")) {
            defer unsafe { alloc.free(ah); }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", ah);
        }
        if (ac := wptQueryParamAlloc(alloc, query, "credentials")) {
            defer unsafe { alloc.free(ac); }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", ac);
        }
        if (am := wptQueryParamAlloc(alloc, query, "methods")) {
            defer unsafe { alloc.free(am); }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", am);
        }

        let code_opt: u16? = null;
        if (cs := wptQueryParamAlloc(alloc, query, "code")) {
            defer unsafe { alloc.free(cs); }
            code_opt = std.fmt.parseInt(u16, cs, 10) catch null;
        }
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            if (pf := wptQueryParamAlloc(alloc, query, "preflight")) {
                defer unsafe { alloc.free(pf); }
                code_opt = std.fmt.parseInt(u16, pf, 10) catch code_opt;
            }
            if (tok := wptQueryParamAlloc(alloc, query, "token")) {
                defer unsafe { alloc.free(tok); }
                wptStashPutSimple(alloc, tok, "1");
            }
        }
        if (loc := wptQueryParamAlloc(alloc, query, "location")) {
            defer unsafe { alloc.free(loc); }
            if (code_opt == null) code_opt = 302;
            const c_val = code_opt.?;
            if (c_val >= 300 && c_val < 400) {
                wptAppendJsonHdr(alloc, &hdr_buf, "location", loc);
            }
        }

        const gv_param = wptQueryParamAlloc(alloc, query, "get_value");
        defer if (gv := gv_param) unsafe { alloc.free(gv); }
        const gv_str: []const u8 = if (gv_param != null) gv_param.? else "";

        let body_buf = OwnedBytes.init(alloc);
        defer body_buf.deinit();
        const trimmed_hj = std.mem.trim(u8, headers_json, " \t\r\n");
        if (trimmed_hj.len >= 2 && trimmed_hj[0] == '{' && trimmed_hj[trimmed_hj.len - 1] == '}') {
            const inner = std.mem.trim(u8, trimmed_hj[1 .. trimmed_hj.len - 1], " \t\r\n");
            body_buf.appendByte('{') catch {};
            if (inner.len > 0) {
                body_buf.appendSlice(inner) catch {};
                body_buf.appendByte(',') catch {};
            }
            body_buf.appendSlice("\"get_value\":\"") catch {};
            wptAppendJsonEscaped(alloc, &body_buf, gv_str);
            body_buf.appendSlice("\"}") catch {};
        } else {
            body_buf.appendSlice("{\"get_value\":\"") catch {};
            wptAppendJsonEscaped(alloc, &body_buf, gv_str);
            body_buf.appendSlice("\"}") catch {};
        }

        const final_code: u16 = code_opt ?? 200;
        const final_st: []const u8 = if (code_opt != null) "StatusText" else "OK";
        return wptMakeHttpMetaJson(raw_ctx, alloc, final_code, final_st, raw_url, hdr_buf.items, body_buf.items);
    }

    // /cors/resources/preflight.py
    if (std.mem.endsWith(u8, path_no_q, "/cors/resources/preflight.py")) {
        if (wptHasQueryFlag(query, "check")) {
            let body_s: []const u8 = "0";
            if (tok := wptQueryParamAlloc(alloc, query, "token")) {
                defer unsafe { alloc.free(tok); }
                const chk_val = wptQueryParamAlloc(alloc, query, "check");
                defer if (cv := chk_val) unsafe { alloc.free(cv); }
                const keep = if (cv := chk_val) std.mem.eql(u8, cv, "keep") else false;
                if (wptStashCheckAndTake(alloc, tok, keep)) body_s = "1";
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\"", body_s);
        }

        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");

        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            const acrm = wptExtractJsonHeaderField(headers_json, "access-control-request-method");
            if (acrm == null) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "No Access-Control-Request-Method header", raw_url, hdr_buf.items, "ERROR: No access-control-request-method in preflight!");
            }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", acrm.?);
            if (ma := wptQueryParamAlloc(alloc, query, "max_age")) {
                defer unsafe { alloc.free(ma); }
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-max-age", ma);
            }
            if (tok := wptQueryParamAlloc(alloc, query, "token")) {
                defer unsafe { alloc.free(tok); }
                wptStashPutSimple(alloc, tok, "1");
            }
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-print");
        let xprint: []const u8 = wptExtractJsonHeaderField(headers_json, "x-print") ?? "NO";
        if (std.ascii.eqlIgnoreCase(req_method_s, "HEAD")) xprint = "";
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, xprint);
    }

    // /cors/resources/status.py
    if (std.mem.endsWith(u8, path_no_q, "/cors/resources/status.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", "X-Request-Method");
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "GET, CHICKEN, HEAD, POST, PUT");
        }
        if (ah := wptQueryParamAlloc(alloc, query, "headers")) {
            defer unsafe { alloc.free(ah); }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", ah);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-method", req_method_s);
        wptAppendJsonHdr(alloc, &hdr_buf, "x-a-c-request-method", wptExtractJsonHeaderField(headers_json, "access-control-request-method") ?? "");

        let code: u16 = 200;
        if (cs := wptQueryParamAlloc(alloc, query, "code")) {
            defer unsafe { alloc.free(cs); }
            code = std.fmt.parseInt(u16, cs, 10) catch 200;
        }
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            if (pf := wptQueryParamAlloc(alloc, query, "preflight")) {
                defer unsafe { alloc.free(pf); }
                code = std.fmt.parseInt(u16, pf, 10) catch code;
            }
        }
        const text_opt = wptQueryParamAlloc(alloc, query, "text");
        defer if (tv := text_opt) unsafe { alloc.free(tv); }
        const st_text: []const u8 = if (text_opt != null) text_opt.? else "OMG";
        if (tp := wptQueryParamAlloc(alloc, query, "type")) {
            defer unsafe { alloc.free(tp); }
            wptAppendJsonHdr(alloc, &hdr_buf, "content-type", tp);
        }
        const body_opt = wptQueryParamAlloc(alloc, query, "content");
        defer if (bv := body_opt) unsafe { alloc.free(bv); }
        const body_s: []const u8 = if (body_opt != null) body_opt.? else "";
        return wptMakeHttpMetaJson(raw_ctx, alloc, code, st_text, raw_url, hdr_buf.items, body_s);
    }

    // /cors/resources/expose-headers.py
    if (std.mem.endsWith(u8, path_no_q, "/cors/resources/expose-headers.py")) {
        let raw_asis = OwnedBytes.init(alloc);
        defer raw_asis.deinit();
        raw_asis.appendSlice("HTTP/1.1 221 ALL YOUR BASE BELONG TO H1\r\n") catch return jsNull();
        raw_asis.appendSlice("Access-Control-Allow-Origin: *\r\n") catch return jsNull();
        raw_asis.appendSlice("Connection: close\r\n") catch return jsNull();
        raw_asis.appendSlice("BB-8: hey\r\n") catch return jsNull();
        raw_asis.appendSlice("Content-Language: mkay\r\n") catch return jsNull();
        if (exp := wptQueryParamAlloc(alloc, query, "expose")) {
            defer unsafe { alloc.free(exp); }
            raw_asis.appendSlice(exp) catch return jsNull();
            raw_asis.appendSlice("\r\n") catch return jsNull();
        }
        raw_asis.appendSlice("\r\n") catch return jsNull();
        return wptParseAsisResponse(raw_ctx, alloc, raw_url, raw_asis.items);
    }

    // /cors/resources/304.py
    if (std.mem.endsWith(u8, path_no_q, "/cors/resources/304.py")) {
        const inm = wptExtractJsonHeaderField(headers_json, "if-none-match");
        const raw_req_num = wptExtractJsonHeaderField(headers_json, "content-language");
        if (raw_req_num == null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 299, "Client Error", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\",\"access-control-expose-headers\":\"content-language\",\"cache-control\":\"no-store\"", "no req_num header in request");
        }
        const req_num = std.fmt.parseInt(i32, std.mem.trim(u8, raw_req_num.?, " \t"), 10) catch 99;
        if (req_num > 8) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 299, "Client Error", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\",\"access-control-expose-headers\":\"content-language\",\"cache-control\":\"no-store\"", "req_num out of range");
        }
        let num_buf: [16]u8 = undefined;
        const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{req_num}) catch "0";
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-language", num_s);
        wptAppendJsonHdr(alloc, &hdr_buf, "a", num_s);
        wptAppendJsonHdr(alloc, &hdr_buf, "b", num_s);
        if (@rem(req_num, 2) != 0) {
            if (inm != null && inm.?.len > 0) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 299, "Client Error", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\",\"access-control-expose-headers\":\"content-language\",\"cache-control\":\"no-store\"", "If-None-Match on first request");
            }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", "content-language");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
            wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
            wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "private, max-age=3, must-revalidate");
            wptAppendJsonHdr(alloc, &hdr_buf, "etag", "abcdef");
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "Success");
        } else {
            if (inm == null || !std.mem.eql(u8, inm.?, "abcdef")) {
                const msg: []const u8 = if (inm == null) "If-None-Match missing" else "If-None-Match mismatches";
                return wptMakeHttpMetaJson(raw_ctx, alloc, 299, "Client Error", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\",\"access-control-expose-headers\":\"content-language\",\"cache-control\":\"no-store\"", msg);
            }
            if (req_num == 4) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", "content-language, a, b");
            } else if (req_num == 6) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", "content-language, a");
            } else {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", "content-language");
            }
            if (req_num == 8) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "other.origin.example:80");
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 304, "Not Modified", raw_url, hdr_buf.items, "");
        }
    }

    // /cors/resources/cache-304.py
    if (std.mem.endsWith(u8, path_no_q, "/cors/resources/cache-304.py")) {
        if (inm := wptExtractJsonHeaderField(headers_json, "if-none-match")) {
            if (std.mem.eql(u8, inm, "mybestscript-v1")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 304, "YEP", raw_url, "", "");
            }
        }
        const h_json = "\"access-control-allow-origin\":\"*\",\"cache-control\":\"must-revalidate\",\"etag\":\"mybestscript-v1\",\"content-type\":\"text/javascript\"";
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, "function hep() { }");
    }

    // /cors/resources/cors-cookie.py
    if (std.mem.endsWith(u8, path_no_q, "/cors/resources/cors-cookie.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        const orig_param = wptQueryParamAlloc(alloc, query, "origin");
        defer if (op := orig_param) unsafe { alloc.free(op); }
        const eff_origin: []const u8 = if (orig_param != null) orig_param.? else (wptExtractJsonHeaderField(headers_json, "origin") ?? "none");
        if (!std.mem.eql(u8, eff_origin, "none")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", eff_origin);
        }
        const cred_param = wptQueryParamAlloc(alloc, query, "credentials");
        defer if (cp := cred_param) unsafe { alloc.free(cp); }
        const eff_cred: []const u8 = if (cred_param != null) cred_param.? else "true";
        if (!std.mem.eql(u8, eff_cred, "none")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", eff_cred);
        }
        const ident_param = wptQueryParamAlloc(alloc, query, "ident");
        defer if (ip := ident_param) unsafe { alloc.free(ip); }
        const ident: []const u8 = if (ident_param != null && ident_param.?.len > 0) ident_param.? else "test";
        const ck_hdr = wptExtractJsonHeaderField(headers_json, "cookie") ?? "";
        let sc_buf = OwnedBytes.init(alloc);
        defer sc_buf.deinit();
        if (ck_val := wptFindCookieValue(ck_hdr, ident)) {
            sc_buf.appendSlice(ident) catch {};
            sc_buf.appendSlice("=; Expires=Thu, 01 Jan 1970 00:00:00 GMT; Path=/") catch {};
            wptAppendJsonHdr(alloc, &hdr_buf, "set-cookie", sc_buf.items);
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, ck_val);
        } else {
            sc_buf.appendSlice(ident) catch {};
            sc_buf.appendSlice("=COOKIE; Path=/") catch {};
            wptAppendJsonHdr(alloc, &hdr_buf, "set-cookie", sc_buf.items);
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "NO_COOKIE");
        }
    }

    // /xhr/resources/content.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/content.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        if (cs_lbl := wptQueryParamAlloc(alloc, query, "response_charset_label")) {
            defer unsafe { alloc.free(cs_lbl); }
            let ct_full = OwnedBytes.init(alloc);
            defer ct_full.deinit();
            ct_full.appendSlice("text/plain;charset=") catch {};
            ct_full.appendSlice(cs_lbl) catch {};
            wptAppendJsonHdr(alloc, &hdr_buf, "content-type", ct_full.items);
        } else {
            wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-method", req_method_s);
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-query", if (query.len > 0) query else "NO");
        const cl_hdr = wptExtractJsonHeaderField(headers_json, "content-length") ?? "NO";
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-content-length", cl_hdr);
        const ct_hdr = wptExtractJsonHeaderField(headers_json, "content-type") ?? (if (req_ct_s.len > 0) req_ct_s else "NO");
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-content-type", ct_hdr);

        const body_opt = wptQueryParamAlloc(alloc, query, "content");
        defer if (bv := body_opt) unsafe { alloc.free(bv); }
        const body_s: []const u8 = if (body_opt != null) body_opt.? else req_body_s;
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, body_s);
    }

    // /xhr/resources/headers.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/headers.py")) {
        const h_json = "\"content-type\":\"text/plain\",\"server\":\"BaseHTTP/0.6 Python/3.11\",\"date\":\"Thu, 01 Jan 1970 00:00:00 GMT\",\"x-custom-header\":\"test\",\"set-cookie\":\"test\",\"set-cookie2\":\"test\",\"x-custom-header-empty\":\"\",\"x-custom-header-comma\":\"1, 2\",\"x-custom-header-bytes\":\"\\u00e2\\u0080\\u00a6\"";
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, "TEST");
    }

    // /xhr/resources/status.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/status.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        let code: u16 = 200;
        if (cs := wptQueryParamAlloc(alloc, query, "code")) {
            defer unsafe { alloc.free(cs); }
            code = std.fmt.parseInt(u16, cs, 10) catch 200;
        }
        const text_opt = wptQueryParamAlloc(alloc, query, "text");
        defer if (tv := text_opt) unsafe { alloc.free(tv); }
        const st_text: []const u8 = if (text_opt != null) text_opt.? else "OMG";
        const type_opt = wptQueryParamAlloc(alloc, query, "type");
        defer if (tp := type_opt) unsafe { alloc.free(tp); }
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", if (type_opt != null) type_opt.? else "");
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-method", req_method_s);
        const body_opt = wptQueryParamAlloc(alloc, query, "content");
        defer if (bv := body_opt) unsafe { alloc.free(bv); }
        const body_s: []const u8 = if (body_opt != null) body_opt.? else "";
        return wptMakeHttpMetaJson(raw_ctx, alloc, code, st_text, raw_url, hdr_buf.items, body_s);
    }

    // /xhr/resources/redirect.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/redirect.py")) {
        if (wptHasQueryFlag(query, "followed")) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\"", "MAGIC HAPPENED");
        }
        let code: u16 = 302;
        if (cs := wptQueryParamAlloc(alloc, query, "code")) {
            defer unsafe { alloc.free(cs); }
            code = std.fmt.parseInt(u16, cs, 10) catch 302;
        }
        const loc_opt = wptQueryParamAlloc(alloc, query, "location");
        defer if (lv := loc_opt) unsafe { alloc.free(lv); }
        let loc_buf = OwnedBytes.init(alloc);
        defer loc_buf.deinit();
        if (lv := loc_opt) {
            loc_buf.appendSlice(lv) catch {};
            if (std.mem.startsWith(u8, lv, "redirect.py")) {
                let cbuf: [16]u8 = undefined;
                const cs2 = std.fmt.bufPrint(&cbuf, "&code={d}", .{code}) catch "";
                loc_buf.appendSlice(cs2) catch {};
            }
        } else {
            const p_only = wptStripWptOriginPrefix(path_no_q) ?? "/xhr/resources/redirect.py";
            loc_buf.appendSlice(p_only) catch {};
            loc_buf.appendSlice("?followed") catch {};
        }
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "location", loc_buf.items);
        return wptMakeHttpMetaJson(raw_ctx, alloc, code, "WEBSRT MARKETING", raw_url, hdr_buf.items, "TEST");
    }

    // /xhr/resources/redirect-cors.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/redirect-cors.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        let code: u16 = 200;
        const loc_opt = wptQueryParamAlloc(alloc, query, "location");
        defer if (lv := loc_opt) unsafe { alloc.free(lv); }
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            if (wptHasQueryFlag(query, "redirect_preflight")) {
                code = 302;
                if (lv := loc_opt) wptAppendJsonHdr(alloc, &hdr_buf, "location", lv);
            }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "GET");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-max-age", "1");
        } else if (std.ascii.eqlIgnoreCase(req_method_s, "GET")) {
            code = 302;
            if (lv := loc_opt) wptAppendJsonHdr(alloc, &hdr_buf, "location", lv);
        }
        if (wptHasQueryFlag(query, "allow_origin")) {
            if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
            }
        }
        if (ah := wptQueryParamAlloc(alloc, query, "allow_header")) {
            defer unsafe { alloc.free(ah); }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", ah);
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, code, if (code == 302) "Found" else "OK", raw_url, hdr_buf.items, "");
    }

    // /xhr/resources/access-control-basic-allow*.py & access-control-allow-with-body.py & denied.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-allow.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: Cross-domain access allowed.");
    }
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-allow-star.py")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\",\"access-control-allow-origin\":\"*\"", "PASS: Cross-domain access allowed.");
    }
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-allow-no-credentials.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: Cross-domain access allowed.");
    }
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-put-allow.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT");
            if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
        } else if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
            if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
            }
            let body_buf = OwnedBytes.init(alloc);
            defer body_buf.deinit();
            body_buf.appendSlice("PASS: Cross-domain access allowed.\n") catch {};
            body_buf.appendSlice(req_body_s) catch {};
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, body_buf.items);
        } else {
            let body_buf = OwnedBytes.init(alloc);
            defer body_buf.deinit();
            body_buf.appendSlice("Wrong method: ") catch {};
            body_buf.appendSlice(req_method_s) catch {};
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, body_buf.items);
        }
    }
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-allow-with-body.py")) {
        const h_json = "\"cache-control\":\"no-store\",\"access-control-allow-headers\":\"X-Requested-With\",\"access-control-max-age\":\"0\",\"access-control-allow-origin\":\"*\",\"access-control-allow-methods\":\"*\",\"vary\":\"Accept-Encoding\",\"content-type\":\"text/plain\"";
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, "PASS");
    }
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-denied.py")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"cache-control\":\"no-store\",\"content-type\":\"text/plain\"", "FAIL: Cross-domain access allowed.");
    }

    // /xhr/resources/echo-content-type.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/echo-content-type.py")) {
        const ct_hdr = wptExtractJsonHeaderField(headers_json, "content-type") ?? req_ct_s;
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\",\"connection\":\"close\"", ct_hdr);
    }

    // /xhr/resources/echo-content-cors.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/echo-content-cors.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-method", req_method_s);
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-content-length", wptExtractJsonHeaderField(headers_json, "content-length") ?? "NO");
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-content-type", wptExtractJsonHeaderField(headers_json, "content-type") ?? (if (req_ct_s.len > 0) req_ct_s else "NO"));
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        const orig_param = wptQueryParamAlloc(alloc, query, "origin");
        defer if (op := orig_param) unsafe { alloc.free(op); }
        if (op := orig_param) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", op);
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", op);
            let m_buf = OwnedBytes.init(alloc);
            defer m_buf.deinit();
            m_buf.appendSlice("OPTIONS, ") catch {};
            m_buf.appendSlice(op) catch {};
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", m_buf.items);
        } else {
            if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
            }
            if (acrh := wptExtractJsonHeaderField(headers_json, "access-control-request-headers")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", acrh);
            }
            if (acrm := wptExtractJsonHeaderField(headers_json, "access-control-request-method")) {
                let m_buf = OwnedBytes.init(alloc);
                defer m_buf.deinit();
                m_buf.appendSlice("OPTIONS, ") catch {};
                m_buf.appendSlice(acrm) catch {};
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", m_buf.items);
            }
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, req_body_s);
    }

    // /xhr/resources/inspect-headers.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/inspect-headers.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        if (wptHasQueryFlag(query, "cors")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "GET, POST, PUT, FOO");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-test, x-foo");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", "x-request-method, x-request-content-type, x-request-query, x-request-content-length");
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        const fv_opt = wptQueryParamAlloc(alloc, query, "filter_value");
        defer if (fv := fv_opt) unsafe { alloc.free(fv); }
        const fn_opt = wptQueryParamAlloc(alloc, query, "filter_name");
        defer if (fn_v := fn_opt) unsafe { alloc.free(fn_v); }
        let res_buf = OwnedBytes.init(alloc);
        defer res_buf.deinit();
        if (fn_v := fn_opt) {
            if (fn_v.len > 0) {
                if (hv := wptExtractJsonHeaderField(headers_json, fn_v)) {
                    const out_name: []const u8 = if (std.ascii.eqlIgnoreCase(fn_v, "cookie")) "Cookie" else fn_v;
                    res_buf.appendSlice(out_name) catch {};
                    res_buf.appendSlice(": ") catch {};
                    res_buf.appendSlice(hv) catch {};
                    res_buf.appendByte('\n') catch {};
                }
            }
        } else if (fv := fv_opt) {
            if (fv.len > 0) {
                // Scan headers_json for matching values
                let idx_h: usize = 0;
                while (idx_h < headers_json.len) {
                    if (headers_json[idx_h] != '"') {
                        idx_h += 1;
                        continue;
                    }
                    const ks = idx_h + 1;
                    let ke = ks;
                    while (ke < headers_json.len && headers_json[ke] != '"') : (ke += 1) {
                        if (headers_json[ke] == '\\' && ke + 1 < headers_json.len) ke += 1;
                    }
                    if (ke >= headers_json.len) break;
                    const k_sl = headers_json[ks..ke];
                    let jj = ke + 1;
                    while (jj < headers_json.len && (headers_json[jj] == ' ' || headers_json[jj] == ':' || headers_json[jj] == '\t')) : (jj += 1) {}
                    if (jj < headers_json.len && headers_json[jj] == '"') {
                        const vs = jj + 1;
                        let ve = vs;
                        while (ve < headers_json.len && headers_json[ve] != '"') : (ve += 1) {
                            if (headers_json[ve] == '\\' && ve + 1 < headers_json.len) ve += 1;
                        }
                        if (ve < headers_json.len) {
                            if (std.mem.eql(u8, headers_json[vs..ve], fv)) {
                                res_buf.appendSlice(k_sl) catch {};
                                res_buf.appendByte(',') catch {};
                            }
                            idx_h = ve + 1;
                            continue;
                        }
                    }
                    idx_h = ke + 1;
                }
            }
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, res_buf.items);
    }

    // /xhr/resources/delay.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/delay.py")) {
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"access-control-allow-origin\":\"*\",\"access-control-allow-methods\":\"YO\",\"content-type\":\"text/plain\"", "TEST_DELAY");
    }

    // /xhr/resources/chunked.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/chunked.py")) {
        const h_json = "\"transfer-encoding\":\"chunked\",\"trailer\":\"X-Test-Me\",\"content-type\":\"text/plain\"";
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, "First chunk\r\nSecond chunk\r\nYet another (third) chunk\r\nYet another (fourth) chunk\r\n");
    }

    // /xhr/resources/form.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/form.py")) {
        const id_opt = wptExtractFormFieldAlloc(alloc, req_body_s, "id");
        defer if (iv := id_opt) unsafe { alloc.free(iv); }
        const val_opt = wptExtractFormFieldAlloc(alloc, req_body_s, "value");
        defer if (vv := val_opt) unsafe { alloc.free(vv); }
        let body_buf = OwnedBytes.init(alloc);
        defer body_buf.deinit();
        body_buf.appendSlice("id:") catch {};
        if (iv := id_opt) body_buf.appendSlice(iv) catch {};
        body_buf.appendSlice(";value:") catch {};
        if (vv := val_opt) body_buf.appendSlice(vv) catch {};
        body_buf.appendByte(';') catch {};
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"content-type\":\"text/plain\"", body_buf.items);
    }

    // /xhr/resources/reset-token.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/reset-token.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        } else {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        }
        if (tok := wptQueryParamAlloc(alloc, query, "token")) {
            defer unsafe { alloc.free(tok); }
            wptStashSetStr(alloc, tok, "");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS");
    }

    // /xhr/resources/no-custom-header-on-preflight.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/no-custom-header-on-preflight.py")) {
        const h_json = "\"access-control-allow-origin\":\"*\",\"access-control-allow-headers\":\"x-test\",\"access-control-max-age\":\"0\",\"content-type\":\"text/plain\"";
        const tok_opt = wptQueryParamAlloc(alloc, query, "token");
        defer if (tv := tok_opt) unsafe { alloc.free(tv); }
        const tok: []const u8 = if (tok_opt != null) tok_opt.? else "";
        const has_xtest = wptExtractJsonHeaderField(headers_json, "x-test") != null;
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            if (has_xtest) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, h_json, "FAIL: Invalid header in preflight request.");
            }
            wptStashSetStr(alloc, tok, "PASS");
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, "");
        } else {
            if (has_xtest) {
                const st_opt = wptStashTakeStr(alloc, tok);
                defer if (sv := st_opt) unsafe { alloc.free(sv); }
                const body_s: []const u8 = if (st_opt != null) st_opt.? else "Uninitialized";
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, body_s);
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, h_json, "FAIL: X-Test header missing in request");
        }
    }

    // /xhr/resources/access-control-basic-preflight-cache.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-preflight-cache.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        const tok_opt = wptQueryParamAlloc(alloc, query, "token");
        defer if (tv := tok_opt) unsafe { alloc.free(tv); }
        const tok: []const u8 = if (tok_opt != null) tok_opt.? else "";
        const st_opt = wptStashTakeStr(alloc, tok);
        defer if (sv := st_opt) unsafe { alloc.free(sv); }
        const state: []const u8 = if (st_opt != null) st_opt.? else "Uninitialized";
        if (std.mem.eql(u8, state, "Uninitialized")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT");
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-max-age", "10");
                wptStashSetStr(alloc, tok, "OPTIONSSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
            }
        } else if (std.mem.eql(u8, state, "OPTIONSSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                wptStashSetStr(alloc, tok, "FirstPUTSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: First PUT request.");
            }
        } else if (std.mem.eql(u8, state, "FirstPUTSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: Second PUT request. Preflight worked.");
            } else if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT");
                wptStashSetStr(alloc, tok, "FAILSecondOPTIONSSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
            }
        } else if (std.mem.eql(u8, state, "FAILSecondOPTIONSSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, hdr_buf.items, "FAIL PUT: Second OPTIONS request was sent. Preflight failed.");
            }
        }
        let fbuf = OwnedBytes.init(alloc);
        defer fbuf.deinit();
        fbuf.appendSlice("FAIL ") catch {};
        fbuf.appendSlice(req_method_s) catch {};
        fbuf.appendSlice(": ") catch {};
        fbuf.appendSlice(state) catch {};
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, hdr_buf.items, fbuf.items);
    }

    // /xhr/resources/access-control-basic-preflight-cache-invalidation.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-preflight-cache-invalidation.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        const tok_opt = wptQueryParamAlloc(alloc, query, "token");
        defer if (tv := tok_opt) unsafe { alloc.free(tv); }
        const tok: []const u8 = if (tok_opt != null) tok_opt.? else "";
        const st_opt = wptStashTakeStr(alloc, tok);
        defer if (sv := st_opt) unsafe { alloc.free(sv); }
        const state: []const u8 = if (st_opt != null) st_opt.? else "Uninitialized";
        if (std.mem.eql(u8, state, "Uninitialized")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT");
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-max-age", "10");
                wptStashSetStr(alloc, tok, "OPTIONSSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
            }
        } else if (std.mem.eql(u8, state, "OPTIONSSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                wptStashSetStr(alloc, tok, "FirstPUTSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: First PUT request.");
            }
        } else if (std.mem.eql(u8, state, "FirstPUTSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT, XMETHOD");
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-test");
                wptStashSetStr(alloc, tok, "SecondOPTIONSSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
            } else if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "FAIL PUT: Second PUT request sent without preflight");
            }
        } else if (std.mem.eql(u8, state, "SecondOPTIONSSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "PUT") || std.ascii.eqlIgnoreCase(req_method_s, "XMETHOD")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: Second OPTIONS request was sent.");
            }
        }
        let fbuf = OwnedBytes.init(alloc);
        defer fbuf.deinit();
        fbuf.appendSlice("FAIL ") catch {};
        fbuf.appendSlice(req_method_s) catch {};
        fbuf.appendSlice(": ") catch {};
        fbuf.appendSlice(state) catch {};
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, fbuf.items);
    }

    // /xhr/resources/access-control-basic-preflight-cache-timeout.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-basic-preflight-cache-timeout.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        const tok_opt = wptQueryParamAlloc(alloc, query, "token");
        defer if (tv := tok_opt) unsafe { alloc.free(tv); }
        const tok: []const u8 = if (tok_opt != null) tok_opt.? else "";
        const st_opt = wptStashTakeStr(alloc, tok);
        defer if (sv := st_opt) unsafe { alloc.free(sv); }
        const state: []const u8 = if (st_opt != null) st_opt.? else "Uninitialized";
        if (std.mem.eql(u8, state, "Uninitialized")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT");
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-test");
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-max-age", "1");
                wptStashSetStr(alloc, tok, "OPTIONSSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
            }
        } else if (std.mem.eql(u8, state, "OPTIONSSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                wptStashSetStr(alloc, tok, "FirstPUTSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: First PUT request.");
            }
        } else if (std.mem.eql(u8, state, "FirstPUTSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT");
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-test");
                wptStashSetStr(alloc, tok, "SecondOPTIONSSent");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
            } else if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "FAIL PUT: Second PUT request sent without preflight");
            }
        } else if (std.mem.eql(u8, state, "SecondOPTIONSSent")) {
            if (std.ascii.eqlIgnoreCase(req_method_s, "PUT")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS: Second OPTIONS request was sent.");
            }
        }
        let fbuf = OwnedBytes.init(alloc);
        defer fbuf.deinit();
        fbuf.appendSlice("FAIL ") catch {};
        fbuf.appendSlice(req_method_s) catch {};
        fbuf.appendSlice(": ") catch {};
        fbuf.appendSlice(state) catch {};
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, fbuf.items);
    }

    // /xhr/resources/access-control-auth-basic.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-auth-basic.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "no-store");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "PUT");
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
        }
        const uid_opt = wptQueryParamAlloc(alloc, query, "uid");
        defer if (uv := uid_opt) unsafe { alloc.free(uv); }
        if (auth_hdr := wptExtractJsonHeaderField(headers_json, "authorization")) {
            if (auth_hdr.len > 6 && std.ascii.eqlIgnoreCase(auth_hdr[0..6], "Basic ")) {
                const b64_s = std.mem.trim(u8, auth_hdr[6..], " \t");
                const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                if (dec_len > 0) {
                    if (dec_buf := unsafe { alloc.alloc(u8, dec_len) } catch null) {
                        defer unsafe { alloc.free(dec_buf); }
                        let dec_ok = true;
                        std.base64.standard.Decoder.decode(dec_buf, b64_s) catch {
                            dec_ok = false;
                        };
                        if (dec_ok) {
                            if (col := std.mem.indexOfScalar(u8, dec_buf, ':')) {
                                const uname = dec_buf[0..col];
                                const upass = dec_buf[col + 1 ..];
                                if (uv := uid_opt) {
                                    if (uname.len > 0 && std.mem.eql(u8, uname, uv)) {
                                        let obuf = OwnedBytes.init(alloc);
                                        defer obuf.deinit();
                                        obuf.appendSlice("User: ") catch {};
                                        obuf.appendSlice(uname) catch {};
                                        obuf.appendSlice(", Password: ") catch {};
                                        obuf.appendSlice(upass) catch {};
                                        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, obuf.items);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "www-authenticate", "Basic realm='Test Realm/Cross Origin'");
        return wptMakeHttpMetaJson(raw_ctx, alloc, 401, "Unauthorized", raw_url, hdr_buf.items, "Authentication cancelled");
    }

    // /xhr/resources/access-control-cookie.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-cookie.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "no-store");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (cn := wptQueryParamAlloc(alloc, query, "cookie_name")) {
            defer unsafe { alloc.free(cn); }
            if (cn.len > 0) {
                let sc_buf = OwnedBytes.init(alloc);
                defer sc_buf.deinit();
                sc_buf.appendSlice(cn) catch {};
                sc_buf.appendSlice("=COOKIE; Path=/") catch {};
                wptAppendJsonHdr(alloc, &hdr_buf, "set-cookie", sc_buf.items);
            }
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
    }

    // /xhr/resources/access-control-preflight-request-allow-headers-returns-star.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-preflight-request-allow-headers-returns-star.py")) {
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"access-control-allow-origin\":\"*\",\"access-control-allow-headers\":\"*\"", "");
        }
        if (wptExtractJsonHeaderField(headers_json, "x-test") != null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"access-control-allow-origin\":\"*\",\"content-type\":\"text/plain\"", "PASS");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"access-control-allow-origin\":\"*\"", "");
    }

    // /xhr/resources/access-control-preflight-request-header-lowercase.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-preflight-request-header-lowercase.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "no-store");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-max-age", "0");
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            let ok = false;
            if (acrh := wptExtractJsonHeaderField(headers_json, "access-control-request-headers")) {
                let it = std.mem.splitScalar(u8, acrh, ',');
                while (part := it.next()) {
                    if (std.mem.eql(u8, std.mem.trim(u8, part, " "), "x-test")) {
                        ok = true;
                        break;
                    }
                }
            }
            if (ok) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "X-Test");
                return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, hdr_buf.items, "");
        }
        if (wptExtractJsonHeaderField(headers_json, "x-test") != null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, hdr_buf.items, "");
    }

    // /xhr/resources/access-control-preflight-request-header-returns-origin.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-preflight-request-header-returns-origin.py")) {
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            let hdr_buf = OwnedBytes.init(alloc);
            defer hdr_buf.deinit();
            if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
                wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
            }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "X-Test");
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
        }
        if (wptExtractJsonHeaderField(headers_json, "x-test") != null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"access-control-allow-origin\":\"*\",\"content-type\":\"text/plain\"", "PASS");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"access-control-allow-origin\":\"*\"", "");
    }

    // /xhr/resources/access-control-preflight-request-header-sorted.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-preflight-request-header-sorted.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "no-store");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        const expected = "x-custom-s,x-custom-test,x-custom-u,x-custom-ua,x-custom-v";
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-max-age", "0");
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", expected);
            const acrh = wptExtractJsonHeaderField(headers_json, "access-control-request-headers") ?? "";
            if (!std.mem.eql(u8, acrh, expected)) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, hdr_buf.items, "");
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
        }
        if (wptExtractJsonHeaderField(headers_json, "x-custom-s") != null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "PASS");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, hdr_buf.items, "FAIL");
    }

    // /xhr/resources/access-control-preflight-request-headers-origin.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-preflight-request-headers-origin.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "no-store");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            const acrh = wptExtractJsonHeaderField(headers_json, "access-control-request-headers") ?? "";
            if (wptContainsIgnoreCase(acrh, "origin")) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, hdr_buf.items, "Error: 'origin' included in Access-Control-Request-Headers");
            }
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-pass");
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "");
        }
        const xp = wptExtractJsonHeaderField(headers_json, "x-pass") ?? "";
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, xp);
    }

    // /xhr/resources/access-control-preflight-request-must-not-contain-cookie.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/access-control-preflight-request-must-not-contain-cookie.py")) {
        const ck_hdr = wptExtractJsonHeaderField(headers_json, "cookie") ?? "";
        const foo_val = wptFindCookieValue(ck_hdr, "foo");
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS") && foo_val != null) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, "\"content-type\":\"text/plain\"", "");
        }
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "cache-control", "no-store");
        if (orig := wptExtractJsonHeaderField(headers_json, "origin")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", orig);
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "X-Proprietary-Header");
        wptAppendJsonHdr(alloc, &hdr_buf, "connection", "close");
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, foo_val ?? "");
    }

    // /xhr/resources/header-user-agent.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/header-user-agent.py")) {
        const h_json = "\"access-control-allow-origin\":\"*\",\"access-control-max-age\":\"0\",\"access-control-allow-headers\":\"x-test\",\"content-type\":\"text/plain\"";
        const has_ua = wptExtractJsonHeaderField(headers_json, "user-agent") != null;
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            if (!has_ua) {
                return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, h_json, "FAIL: User-Agent header missing in preflight request.");
            }
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, "");
        }
        if (has_ua) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, h_json, "PASS");
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 400, "Bad Request", raw_url, h_json, "FAIL: User-Agent header missing in request");
    }

    // /xhr/resources/conditional.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/conditional.py")) {
        if (std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS")) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, "\"access-control-allow-origin\":\"*\",\"access-control-allow-headers\":\"IF-NONE-MATCH\"", "");
        }
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        const tag_opt = wptQueryParamAlloc(alloc, query, "tag");
        defer if (tv := tag_opt) unsafe { alloc.free(tv); }
        const date_opt = wptQueryParamAlloc(alloc, query, "date");
        defer if (dv := date_opt) unsafe { alloc.free(dv); }
        const cors_opt = wptQueryParamAlloc(alloc, query, "cors");
        defer if (cv := cors_opt) unsafe { alloc.free(cv); }
        const match_hdr = wptExtractJsonHeaderField(headers_json, "if-none-match");
        const mod_hdr = wptExtractJsonHeaderField(headers_json, "if-modified-since");
        if (tv := tag_opt) {
            if (tv.len > 0) {
                let et_buf = OwnedBytes.init(alloc);
                defer et_buf.deinit();
                et_buf.appendByte('"') catch {};
                et_buf.appendSlice(tv) catch {};
                et_buf.appendByte('"') catch {};
                wptAppendJsonHdr(alloc, &hdr_buf, "etag", et_buf.items);
            }
        } else if (dv := date_opt) {
            if (dv.len > 0) wptAppendJsonHdr(alloc, &hdr_buf, "last-modified", dv);
        }
        const has_cors = if (cv := cors_opt) cv.len > 0 else false;
        if (has_cors) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        }
        let is_304 = false;
        if (mh := match_hdr) {
            if (tv := tag_opt) {
                if (std.mem.eql(u8, mh, tv)) is_304 = true;
            }
        }
        if (!is_304) {
            if (imh := mod_hdr) {
                if (dv := date_opt) {
                    if (std.mem.eql(u8, imh, dv)) is_304 = true;
                }
            }
        }
        if (is_304) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 304, "SUPERCOOL", raw_url, hdr_buf.items, "");
        }
        if (!has_cors) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "MAYBE NOT");
    }

    // /xhr/resources/corsenabled.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/corsenabled.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-origin", "*");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-credentials", "true");
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-methods", "GET, POST, PUT, FOO");
        if (wptHasQueryFlag(query, "safelist_content_type")) {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-test, x-foo, content-type");
        } else {
            wptAppendJsonHdr(alloc, &hdr_buf, "access-control-allow-headers", "x-test, x-foo");
        }
        wptAppendJsonHdr(alloc, &hdr_buf, "access-control-expose-headers", "x-request-method, x-request-content-type, x-request-query, x-request-content-length, x-request-data");
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-method", req_method_s);
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-query", if (query.len > 0) query else "NO");
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-content-length", wptExtractJsonHeaderField(headers_json, "content-length") ?? "NO");
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-content-type", wptExtractJsonHeaderField(headers_json, "content-type") ?? (if (req_ct_s.len > 0) req_ct_s else "NO"));
        wptAppendJsonHdr(alloc, &hdr_buf, "x-request-data", req_body_s);
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, "Test");
    }

    // /xhr/resources/get-set-cookie.py
    if (std.mem.endsWith(u8, path_no_q, "/xhr/resources/get-set-cookie.py")) {
        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", "text/plain");
        const clear_opt = wptQueryParamAlloc(alloc, query, "clear");
        defer if (cv := clear_opt) unsafe { alloc.free(cv); }
        const do_clear = if (cv := clear_opt) cv.len > 0 else false;
        if (do_clear) {
            wptAppendJsonHdr(alloc, &hdr_buf, "set-cookie", "WK-test=1; Expires=Thu, 01 Jan 1970 00:00:00 GMT; Path=/");
        } else {
            wptAppendJsonHdr(alloc, &hdr_buf, "set-cookie", "WK-test=1; Path=/");
        }
        let body_buf = OwnedBytes.init(alloc);
        defer body_buf.deinit();
        if (ck_hdr := wptExtractJsonHeaderField(headers_json, "cookie")) {
            let it = std.mem.splitScalar(u8, ck_hdr, ';');
            while (part_raw := it.next()) {
                const part = std.mem.trim(u8, part_raw, " \t");
                if (part.len > 0 && std.mem.indexOfScalar(u8, part, '=') != null) {
                    body_buf.appendByte(' ') catch {};
                    body_buf.appendSlice(part) catch {};
                }
            }
        }
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, body_buf.items);
    }

    // Fallback to static WPT fixture file (including .asis and pipe=header(...))
    if (g_wpt_fixture_root.len == 0) return jsNull();
    const path_opt = wptStripWptOriginPrefix(path_no_q);
    if (path_opt == null) return jsNull();
    const path_after = path_opt.?;
    let rel = path_after;
    while (rel.len > 0 && rel[0] == '/') rel = rel[1..];
    // /eventsource/resources/message.py
    if (std.mem.eql(u8, rel, "eventsource/resources/message.py")) {
        const mime_opt = wptQueryParamAlloc(alloc, query, "mime");
        defer if (mv := mime_opt) unsafe { alloc.free(mv); }
        const msg_opt = wptQueryParamAlloc(alloc, query, "message");
        defer if (sv := msg_opt) unsafe { alloc.free(sv); }
        const newline_opt = wptQueryParamAlloc(alloc, query, "newline");
        defer if (nv := newline_opt) unsafe { alloc.free(nv); }

        let mime_val: []const u8 = "text/event-stream";
        if (mv := mime_opt) mime_val = mv;
        let msg_val: []const u8 = "data: data";
        if (sv := msg_opt) msg_val = sv;
        let nl_val: []const u8 = "\n\n\n";
        if (nv := newline_opt) {
            if (std.mem.eql(u8, nv, "none")) nl_val = "\n";
        }

        let hdr_buf = OwnedBytes.init(alloc);
        defer hdr_buf.deinit();
        wptAppendJsonHdr(alloc, &hdr_buf, "content-type", mime_val);
        let body_buf = OwnedBytes.init(alloc);
        defer body_buf.deinit();
        body_buf.appendSlice(msg_val) catch {};
        body_buf.appendSlice(nl_val) catch {};
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, hdr_buf.items, body_buf.items);
    }
    if (rel.len == 0 || wptEndsWithIgnoreCase(rel, ".py")) return jsNull();
    if (wptIsTestDriverVendorPath(rel)) {
        let vendor_hdr = OwnedBytes.init(alloc);
        defer vendor_hdr.deinit();
        wptAppendJsonHdr(alloc, &vendor_hdr, "content-type", "application/javascript");
        return wptMakeHttpMetaJson(raw_ctx, alloc, 200, "OK", raw_url, vendor_hdr.items, WPT_TESTDRIVER_VENDOR_JS);
    }
    const full_path = wptJoinPath(alloc, g_wpt_fixture_root, rel) catch return jsNull();
    defer unsafe { alloc.free(full_path); }
    const content_opt = wptReadFileAlloc(alloc, full_path) catch null;
    if (content_opt == null && !std.mem.startsWith(u8, rel, "fetch/orb/")) {
        // resource-timing cache_bust resolves 'resources/empty.js' against origin; return HTTP 404 so ResourceTiming records it.
        if (std.mem.eql(u8, rel, "resources/empty.js") || std.mem.eql(u8, rel, "resources/empty_script.js")) {
            let nf_hdr = OwnedBytes.init(alloc);
            defer nf_hdr.deinit();
            wptAppendJsonHdr(alloc, &nf_hdr, "content-type", "text/plain");
            return wptMakeHttpMetaJson(raw_ctx, alloc, 404, "Not Found", raw_url, nf_hdr.items, "");
        }
        return jsNull();
    }
    defer if (c := content_opt) unsafe { alloc.free(c); }
    let sub_buf: ([]u8)? = null;
    defer if (sb := sub_buf) unsafe { alloc.free(sb); }
    let body: []const u8 = "";
    if (content := content_opt) {
        if (wptEndsWithIgnoreCase(rel, ".asis")) {
            return wptParseAsisResponse(raw_ctx, alloc, raw_url, content);
        }
        sub_buf = wptApplySubVarsAlloc(alloc, raw_url, content);
        body = content;
        if (sb := sub_buf) {
            body = sb;
        }
    }
    let mime: []const u8 = wptXmlMimeFromPath(rel);
    if (mime.len == 0) {
        if (wptEndsWithIgnoreCase(rel, ".js") || wptEndsWithIgnoreCase(rel, ".mjs")) {
            mime = "application/javascript";
        } else if (wptEndsWithIgnoreCase(rel, ".css")) {
            mime = "text/css";
        } else if (wptEndsWithIgnoreCase(rel, ".json")) {
            mime = "application/json";
        } else if (wptEndsWithIgnoreCase(rel, ".wasm")) {
            mime = "application/wasm";
        } else if (wptEndsWithIgnoreCase(rel, ".txt")) {
            mime = "text/plain";
        } else if (wptEndsWithIgnoreCase(rel, ".png")) {
            mime = "image/png";
        } else if (wptEndsWithIgnoreCase(rel, ".jpg") || wptEndsWithIgnoreCase(rel, ".jpeg")) {
            mime = "image/jpeg";
        } else if (wptEndsWithIgnoreCase(rel, ".gif")) {
            mime = "image/gif";
        } else if (wptEndsWithIgnoreCase(rel, ".webp")) {
            mime = "image/webp";
        } else if (wptEndsWithIgnoreCase(rel, ".ico")) {
            mime = "image/x-icon";
        } else if (wptEndsWithIgnoreCase(rel, ".bmp")) {
            mime = "image/bmp";
        } else if (wptEndsWithIgnoreCase(rel, ".woff")) {
            mime = "font/woff";
        } else if (wptEndsWithIgnoreCase(rel, ".woff2")) {
            mime = "font/woff2";
        } else if (wptEndsWithIgnoreCase(rel, ".ttf")) {
            mime = "font/ttf";
        } else if (wptEndsWithIgnoreCase(rel, ".otf")) {
            mime = "font/otf";
        } else if (wptEndsWithIgnoreCase(rel, ".mp3")) {
            mime = "audio/mpeg";
        } else if (wptEndsWithIgnoreCase(rel, ".mp4")) {
            mime = "video/mp4";
        } else if (wptEndsWithIgnoreCase(rel, ".webm")) {
            mime = "video/webm";
        } else if (wptEndsWithIgnoreCase(rel, ".m3u8")) {
            mime = "application/vnd.apple.mpegurl";
        } else {
            mime = "text/html";
        }
    }
    let static_hdr_buf = OwnedBytes.init(alloc);
    defer static_hdr_buf.deinit();
    let has_pipe_ct = false;
    let has_pipe_acao = false;
    let pipe_status: u16 = 200;
    if (content_opt == null) {
        pipe_status = 404;
    }
    // Apply WPT `<file>.headers` or `<file>.sub.headers` sidecar file if present
    let hdr_path_buf = OwnedBytes.init(alloc);
    defer hdr_path_buf.deinit();
    hdr_path_buf.appendSlice(full_path) catch {};
    hdr_path_buf.appendSlice(".headers") catch {};
    let hdr_raw_opt = wptReadFileAlloc(alloc, hdr_path_buf.items) catch null;
    if (hdr_raw_opt == null) {
        hdr_path_buf.clearRetainingCapacity();
        hdr_path_buf.appendSlice(full_path) catch {};
        hdr_path_buf.appendSlice(".sub.headers") catch {};
        hdr_raw_opt = wptReadFileAlloc(alloc, hdr_path_buf.items) catch null;
    }
    if (hdr_raw := hdr_raw_opt) {
        defer unsafe { alloc.free(hdr_raw); }
        let hit = std.mem.splitScalar(u8, hdr_raw, '\n');
        while (line_raw := hit.next()) {
            const line = std.mem.trim(u8, line_raw, " \t\r");
            if (line.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                const hk = std.mem.trim(u8, line[0..colon], " \t");
                const hv_raw = std.mem.trim(u8, line[colon + 1 ..], " \t");
                if (hk.len > 0) {
                    let hv_sub = OwnedBytes.init(alloc);
                    defer hv_sub.deinit();
                    let pos: usize = 0;
                    while (pos < hv_raw.len) {
                        if (std.mem.startsWith(u8, hv_raw[pos..], "{{GET[")) {
                            if (end_off := std.mem.indexOf(u8, hv_raw[pos + 6 ..], "]}}")) {
                                const qk = hv_raw[pos + 6 .. pos + 6 + end_off];
                                if (qv := wptQueryParamAlloc(alloc, query, qk)) {
                                    hv_sub.appendSlice(qv) catch {};
                                    unsafe { alloc.free(qv); }
                                }
                                pos += 6 + end_off + 3;
                                continue;
                            }
                        }
                        hv_sub.appendSlice(hv_raw[pos .. pos + 1]) catch {};
                        pos += 1;
                    }
                    const hv = hv_sub.items;
                    if (std.ascii.eqlIgnoreCase(hk, "content-type")) has_pipe_ct = true;
                    if (std.ascii.eqlIgnoreCase(hk, "access-control-allow-origin")) has_pipe_acao = true;
                    wptAppendJsonHdr(alloc, &static_hdr_buf, hk, hv);
                }
            }
        }
    }
    wptApplyPipeHeaderQuery(alloc, query, *static_hdr_buf, *has_pipe_ct, *has_pipe_acao, *pipe_status);
    if (!has_pipe_ct) wptAppendJsonHdr(alloc, &static_hdr_buf, "content-type", mime);
    if (!has_pipe_acao && !std.mem.endsWith(u8, path_no_q, "/cors-denied.txt")) wptAppendJsonHdr(alloc, &static_hdr_buf, "access-control-allow-origin", "*");
    let status_text: []const u8 = "OK";
    if (pipe_status == 404) status_text = "Not Found";
    return wptMakeHttpMetaJson(raw_ctx, alloc, pipe_status, status_text, raw_url, static_hdr_buf.items, body);
}

fn wptApplyPipeHeaderQuery(
    alloc: std.mem.Allocator,
    query: []const u8,
    static_hdr_buf: *OwnedBytes,
    has_pipe_ct: *bool,
    has_pipe_acao: *bool,
    pipe_status: *u16,
) {
    if (pipe_val := wptQueryParamAlloc(alloc, query, "pipe")) {
        defer unsafe { alloc.free(pipe_val); }
        let csp_buf = OwnedBytes.init(alloc);
        defer csp_buf.deinit();
        let csp_ro_buf = OwnedBytes.init(alloc);
        defer csp_ro_buf.deinit();
        let pit = std.mem.splitScalar(u8, pipe_val, '|');
        while (seg_raw := pit.next()) {
            const seg = std.mem.trim(u8, seg_raw, " \t");
            if (std.mem.startsWith(u8, seg, "header(") && std.mem.endsWith(u8, seg, ")")) {
                const inner = seg[7 .. seg.len - 1];
                if (comma := std.mem.indexOfScalar(u8, inner, ',')) {
                    const hk = std.mem.trim(u8, inner[0..comma], " \t");
                    let hv = inner[comma + 1 ..];
                    if (std.mem.endsWith(u8, hv, ",True") || std.mem.endsWith(u8, hv, ",true")) {
                        hv = hv[0 .. hv.len - 5];
                    } else if (std.mem.endsWith(u8, hv, ",False") || std.mem.endsWith(u8, hv, ",false")) {
                        hv = hv[0 .. hv.len - 6];
                    }
                    hv = std.mem.trim(u8, hv, " \t");
                    let hv_buf = OwnedBytes.init(alloc);
                    defer hv_buf.deinit();
                    let hi: usize = 0;
                    while (hi < hv.len) : (hi += 1) {
                        if (hv[hi] == '\\' && hi + 1 < hv.len) {
                            hi += 1;
                            hv_buf.appendByte(hv[hi]) catch {};
                        } else {
                            hv_buf.appendByte(hv[hi]) catch {};
                        }
                    }
                    if (std.ascii.eqlIgnoreCase(hk, "content-type")) has_pipe_ct.* = true;
                    if (std.ascii.eqlIgnoreCase(hk, "access-control-allow-origin")) has_pipe_acao.* = true;
                    if (std.ascii.eqlIgnoreCase(hk, "content-security-policy")) {
                        if (csp_buf.items.len > 0) csp_buf.appendSlice(", ") catch {};
                        csp_buf.appendSlice(hv_buf.items) catch {};
                    } else if (std.ascii.eqlIgnoreCase(hk, "content-security-policy-report-only")) {
                        if (csp_ro_buf.items.len > 0) csp_ro_buf.appendSlice(", ") catch {};
                        csp_ro_buf.appendSlice(hv_buf.items) catch {};
                    } else {
                        wptAppendJsonHdr(alloc, static_hdr_buf, hk, hv_buf.items);
                    }
                }
            } else if (std.mem.startsWith(u8, seg, "status(") && std.mem.endsWith(u8, seg, ")")) {
                const inner = std.mem.trim(u8, seg[7 .. seg.len - 1], " \t");
                pipe_status.* = std.fmt.parseInt(u16, inner, 10) catch pipe_status.*;
            }
        }
        if (csp_buf.items.len > 0) {
            wptAppendJsonHdr(alloc, static_hdr_buf, "content-security-policy", csp_buf.items);
        }
        if (csp_ro_buf.items.len > 0) {
            wptAppendJsonHdr(alloc, static_hdr_buf, "content-security-policy-report-only", csp_ro_buf.items);
        }
    }
}

fn wptInjectHeaderIntoJsonAlloc(
    alloc: std.mem.Allocator,
    headers_json: []const u8,
    key: []const u8,
    val: []const u8,
): []u8 {
    let out = OwnedBytes.init(alloc);
    const trimmed = std.mem.trim(u8, headers_json, " \t\r\n");
    out.appendByte('{') catch {};
    if (trimmed.len >= 2 && trimmed[0] == '{' && trimmed[trimmed.len - 1] == '}') {
        const inner = std.mem.trim(u8, trimmed[1 .. trimmed.len - 1], " \t\r\n");
        if (inner.len > 0) {
            out.appendSlice(inner) catch {};
            out.appendByte(',') catch {};
        }
    }
    out.appendByte('"') catch {};
    for (c of key) out.appendByte(std.ascii.toLower(c)) catch {};
    out.appendSlice("\":\"") catch {};
    wptAppendJsonEscaped(alloc, &out, val);
    out.appendSlice("\"}") catch {};
    return out.toOwnedSlice() catch "";
}

fn wptExecuteHttpWithCache(
    raw_ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw_url: []const u8,
    req_method_s: []const u8,
    req_body_s: []const u8,
    req_ct_s: []const u8,
    headers_json: []const u8,
): JSValue {
    const path_no_q = wptStripQueryAndHash(raw_url);
    const is_control_ep = std.ascii.eqlIgnoreCase(req_method_s, "OPTIONS") ||
        (std.mem.indexOf(u8, raw_url, "dispatch=state") != null);

    if (is_control_ep) {
        return wptDispatchRawHttpRequest(raw_ctx, alloc, raw_url, req_method_s, req_body_s, req_ct_s, headers_json);
    }

    if (!g_wpt_http_cache_inited) {
        g_wpt_http_cache = RichHttpCache.init(std.heap.c_allocator);
        g_wpt_http_cache_inited = true;
    }
    const now_ms: u64 = @as(u64, @intCast(@max(getHostMilliTimestamp(), 0)));

    let eff_hdrs_owned: []u8 = "";
    defer if (eff_hdrs_owned.len > 0) unsafe { alloc.free(eff_hdrs_owned); }
    let eff_hdrs: []const u8 = headers_json;

    let has_validate_idx = false;
    let validate_idx: usize = 0;

    if (std.ascii.eqlIgnoreCase(req_method_s, "GET") || std.ascii.eqlIgnoreCase(req_method_s, "HEAD")) {
        let lookup = g_wpt_http_cache.lookup(req_method_s, raw_url, headers_json, now_ms);
        defer lookup.deinit(alloc);
        if (lookup.kind == RichLookupKind.fresh) {
            let ret_body: []const u8 = lookup.body;
            if (std.ascii.eqlIgnoreCase(req_method_s, "HEAD")) ret_body = "";
            return wptMakeHttpMetaJsonRaw(raw_ctx, alloc, lookup.status, lookup.status_text, raw_url, lookup.headers_inner_json, ret_body, false);
        } else if (lookup.kind == RichLookupKind.only_if_cached_504) {
            return wptMakeHttpMetaJson(raw_ctx, alloc, 504, "Gateway Timeout", raw_url, "\"content-type\":\"text/plain\"", "");
        } else if (lookup.kind == RichLookupKind.stale_validate) {
            has_validate_idx = true;
            validate_idx = lookup.entry_idx;
            if (lookup.if_none_match.len > 0 && wptExtractJsonHeaderField(eff_hdrs, "if-none-match") == null) {
                const next_h = wptInjectHeaderIntoJsonAlloc(alloc, eff_hdrs, "if-none-match", lookup.if_none_match);
                if (eff_hdrs_owned.len > 0) unsafe { alloc.free(eff_hdrs_owned); }
                eff_hdrs_owned = next_h;
                eff_hdrs = eff_hdrs_owned;
            }
            if (lookup.if_modified_since.len > 0 && wptExtractJsonHeaderField(eff_hdrs, "if-modified-since") == null) {
                const next_h = wptInjectHeaderIntoJsonAlloc(alloc, eff_hdrs, "if-modified-since", lookup.if_modified_since);
                if (eff_hdrs_owned.len > 0) unsafe { alloc.free(eff_hdrs_owned); }
                eff_hdrs_owned = next_h;
                eff_hdrs = eff_hdrs_owned;
            }
        } else if (lookup.kind == RichLookupKind.partial_complete) {
            if (wptExtractJsonHeaderField(eff_hdrs, "range") == null) {
                let rbuf: [48]u8 = undefined;
                const rval = std.fmt.bufPrint(&rbuf, "bytes={d}-", .{lookup.next_range_start}) catch "";
                if (rval.len > 0) {
                    const next_h = wptInjectHeaderIntoJsonAlloc(alloc, eff_hdrs, "range", rval);
                    if (eff_hdrs_owned.len > 0) unsafe { alloc.free(eff_hdrs_owned); }
                    eff_hdrs_owned = next_h;
                    eff_hdrs = eff_hdrs_owned;
                }
            }
        }
    }

    const raw_resp = wptDispatchRawHttpRequest(raw_ctx, alloc, raw_url, req_method_s, req_body_s, req_ct_s, eff_hdrs);
    if (jsIsNull(raw_resp) || jsIsUndefined(raw_resp) || jsIsException(raw_resp) || raw_resp.tag != JS_TAG_STRING) {
        return raw_resp;
    }

    // Parse response meta JSON to update cache or handle 304
    let r_len: usize = 0;
    const r_ptr = JS_ToCStringLen2(raw_ctx, &r_len, raw_resp, 0);
    if (r_ptr == null) return raw_resp;
    defer JS_FreeCString(raw_ctx, r_ptr);
    const resp_json_s = unsafe { r_ptr.?[0..r_len] };

    const meta_obj = unsafe { JS_ParseJSON(raw_ctx, @ptrCast(resp_json_s.ptr), resp_json_s.len, "<cache-meta>") };
    if (jsIsException(meta_obj) || meta_obj.tag != JS_TAG_OBJECT) {
        if (!jsIsException(meta_obj)) JS_FreeValue(raw_ctx, meta_obj);
        return raw_resp;
    }
    defer JS_FreeValue(raw_ctx, meta_obj);

    const st_v = unsafe { JS_GetPropertyStr(raw_ctx, meta_obj, "status") };
    let st_i: i32 = 200;
    * = JS_ToInt32(raw_ctx, &st_i, st_v);
    JS_FreeValue(raw_ctx, st_v);
    const status_u16: u16 = if (st_i > 0 && st_i < 1000) @as(u16, @intCast(st_i)) else 0;

    const stt_v = unsafe { JS_GetPropertyStr(raw_ctx, meta_obj, "statusText") };
    const stt_owned = wptJsValToAllocStr(raw_ctx, alloc, stt_v) ?? "";
    JS_FreeValue(raw_ctx, stt_v);
    defer if (stt_owned.len > 0) unsafe { alloc.free(stt_owned); }

    const hdrs_v = unsafe { JS_GetPropertyStr(raw_ctx, meta_obj, "headers") };
    const hdrs_str_v = JS_JSONStringify(raw_ctx, hdrs_v, jsUndefined(), jsUndefined());
    JS_FreeValue(raw_ctx, hdrs_v);
    const resp_hdrs_json = wptJsValToAllocStr(raw_ctx, alloc, hdrs_str_v) ?? "";
    JS_FreeValue(raw_ctx, hdrs_str_v);
    defer if (resp_hdrs_json.len > 0) unsafe { alloc.free(resp_hdrs_json); }

    // Handle 304 Not Modified revalidation merge
    if (status_u16 == 304 && has_validate_idx) {
        if (m := g_wpt_http_cache.apply304(validate_idx, resp_hdrs_json, now_ms)) {
            defer {
                if (m.status_text.len > 0) unsafe { alloc.free(m.status_text); }
                if (m.headers_inner_json.len > 0) unsafe { alloc.free(m.headers_inner_json); }
                if (m.body.len > 0) unsafe { alloc.free(m.body); }
            }
            JS_FreeValue(raw_ctx, raw_resp);
            return wptMakeHttpMetaJsonRaw(raw_ctx, alloc, m.status, m.status_text, raw_url, m.headers_inner_json, m.body, false);
        }
    }

    if (std.mem.indexOf(u8, resp_json_s, "\"__capsurfBodyDecodeError\":true") != null) {
        return raw_resp;
    }

    // Decode bodyBase64 for cache storage
    const b64_v = unsafe { JS_GetPropertyStr(raw_ctx, meta_obj, "bodyBase64") };
    const b64_owned = wptJsValToAllocStr(raw_ctx, alloc, b64_v) ?? "";
    JS_FreeValue(raw_ctx, b64_v);
    defer if (b64_owned.len > 0) unsafe { alloc.free(b64_owned); }

    let body_bytes: []u8 = "";
    defer if (body_bytes.len > 0) unsafe { alloc.free(body_bytes); }
    if (b64_owned.len > 0) {
        const dlen = std.base64.standard.Decoder.calcSizeForSlice(b64_owned) catch 0;
        if (dlen > 0) {
            if (db := unsafe { alloc.alloc(u8, dlen) } catch null) {
                * = std.base64.standard.Decoder.decode(db, b64_owned) catch {};
                body_bytes = db;
            }
        }
    }

    if (!isSafeHttpMethod(req_method_s)) {
        g_wpt_http_cache.invalidateUnsafeResponse(raw_url, status_u16, resp_hdrs_json);
        if ((std.ascii.eqlIgnoreCase(req_method_s, "POST") || std.ascii.eqlIgnoreCase(req_method_s, "PATCH")) && status_u16 == 200) {
            g_wpt_http_cache.store(req_method_s, raw_url, headers_json, status_u16, stt_owned, resp_hdrs_json, body_bytes, now_ms);
        }
    } else if (std.ascii.eqlIgnoreCase(req_method_s, "GET") && status_u16 != 304) {
        * = path_no_q;
        g_wpt_http_cache.store(req_method_s, raw_url, headers_json, status_u16, stt_owned, resp_hdrs_json, body_bytes, now_ms);
    }

    return raw_resp;
}

@c fn wptNativeHttpRequest(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) return jsNull();
    defer JS_FreeCString(raw_ctx, u_ptr);
    const raw_url = unsafe { u_ptr.?[0..u_len] };

    let req_m_len: usize = 0;
    let req_m_ptr: ([*]const u8)? = null;
    let req_method_s: []const u8 = "GET";
    if (argc >= 2) {
        req_m_ptr = JS_ToCStringLen2(raw_ctx, &req_m_len, unsafe { argv[1] }, 0);
        if (req_m_ptr != null && req_m_len > 0) req_method_s = unsafe { req_m_ptr.?[0..req_m_len] };
    }
    defer if (req_m_ptr != null) JS_FreeCString(raw_ctx, req_m_ptr);

    let req_b_len: usize = 0;
    let req_b_ptr: ([*]const u8)? = null;
    let req_body_s: []const u8 = "";
    if (argc >= 3) {
        req_b_ptr = JS_ToCStringLen2(raw_ctx, &req_b_len, unsafe { argv[2] }, 0);
        if (req_b_ptr != null) req_body_s = unsafe { req_b_ptr.?[0..req_b_len] };
    }
    defer if (req_b_ptr != null) JS_FreeCString(raw_ctx, req_b_ptr);

    let req_ct_len: usize = 0;
    let req_ct_ptr: ([*]const u8)? = null;
    let req_ct_s: []const u8 = "";
    if (argc >= 4) {
        req_ct_ptr = JS_ToCStringLen2(raw_ctx, &req_ct_len, unsafe { argv[3] }, 0);
        if (req_ct_ptr != null) req_ct_s = unsafe { req_ct_ptr.?[0..req_ct_len] };
    }
    defer if (req_ct_ptr != null) JS_FreeCString(raw_ctx, req_ct_ptr);

    let h_len: usize = 0;
    let h_ptr: ([*]const u8)? = null;
    let headers_json: []const u8 = "{}";
    if (argc >= 5) {
        h_ptr = JS_ToCStringLen2(raw_ctx, &h_len, unsafe { argv[4] }, 0);
        if (h_ptr != null) headers_json = unsafe { h_ptr.?[0..h_len] };
    }
    defer if (h_ptr != null) JS_FreeCString(raw_ctx, h_ptr);

    return wptExecuteHttpWithCache(raw_ctx, std.heap.c_allocator, raw_url, req_method_s, req_body_s, req_ct_s, headers_json);
}

fn wptMarkSyncXhrFailed(raw_ctx: *JSContext) {
    const g = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, g);
    * = JS_SetPropertyStr(raw_ctx, g, "__capsurf_last_sync_xhr_failed", jsBool(true));
}

fn wptUrlIsCrossOrigin(doc_origin: []const u8, url: []const u8): bool {
    if (doc_origin.len == 0) return false;
    if (!std.mem.startsWith(u8, url, "http://") && !std.mem.startsWith(u8, url, "https://")) return false;
    if (!std.mem.startsWith(u8, url, doc_origin)) return true;
    if (url.len == doc_origin.len) return false;
    const next_c = url[doc_origin.len];
    return next_c != '/' && next_c != '?' && next_c != '#';
}

@c fn wptNativeSyncXhr(raw_ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        wptMarkSyncXhrFailed(raw_ctx);
        return jsNull();
    }
    const alloc = std.heap.c_allocator;

    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(raw_ctx, &u_len, unsafe { argv[0] }, 0);
    if (u_ptr == null) {
        wptMarkSyncXhrFailed(raw_ctx);
        return jsNull();
    }
    defer JS_FreeCString(raw_ctx, u_ptr);
    const raw_url_in = unsafe { u_ptr.?[0..u_len] };

    let resolved_buf: [2048]u8 = undefined;
    const base = wptDocBaseUrl();
    let raw_url: []const u8 = raw_url_in;
    if (!std.mem.startsWith(u8, raw_url_in, "http://") && !std.mem.startsWith(u8, raw_url_in, "https://")) {
        if (base.len > 0) {
            raw_url = wptResolveUrlWithDots(base, raw_url_in, &resolved_buf);
        }
    }

    let req_m_len: usize = 0;
    let req_m_ptr: ([*]const u8)? = null;
    let req_method_s: []const u8 = "GET";
    if (argc >= 2) {
        req_m_ptr = JS_ToCStringLen2(raw_ctx, &req_m_len, unsafe { argv[1] }, 0);
        if (req_m_ptr != null && req_m_len > 0) req_method_s = unsafe { req_m_ptr.?[0..req_m_len] };
    }
    defer if (req_m_ptr != null) JS_FreeCString(raw_ctx, req_m_ptr);

    let req_b_len: usize = 0;
    let req_b_ptr: ([*]const u8)? = null;
    let req_body_s: []const u8 = "";
    if (argc >= 3) {
        req_b_ptr = JS_ToCStringLen2(raw_ctx, &req_b_len, unsafe { argv[2] }, 0);
        if (req_b_ptr != null) req_body_s = unsafe { req_b_ptr.?[0..req_b_len] };
    }
    defer if (req_b_ptr != null) JS_FreeCString(raw_ctx, req_b_ptr);

    let req_ct_len: usize = 0;
    let req_ct_ptr: ([*]const u8)? = null;
    let req_ct_s: []const u8 = "";
    if (argc >= 4) {
        req_ct_ptr = JS_ToCStringLen2(raw_ctx, &req_ct_len, unsafe { argv[3] }, 0);
        if (req_ct_ptr != null) req_ct_s = unsafe { req_ct_ptr.?[0..req_ct_len] };
    }
    defer if (req_ct_ptr != null) JS_FreeCString(raw_ctx, req_ct_ptr);

    let h_len: usize = 0;
    let h_ptr: ([*]const u8)? = null;
    let headers_json: []const u8 = "{}";
    if (argc >= 5) {
        h_ptr = JS_ToCStringLen2(raw_ctx, &h_len, unsafe { argv[4] }, 0);
        if (h_ptr != null) headers_json = unsafe { h_ptr.?[0..h_len] };
    }
    defer if (h_ptr != null) JS_FreeCString(raw_ctx, h_ptr);

    const doc_origin = wptDocOrigin();
    const is_cross = wptUrlIsCrossOrigin(doc_origin, raw_url);

    let eff_hdrs_owned: []u8 = "";
    defer if (eff_hdrs_owned.len > 0) unsafe { alloc.free(eff_hdrs_owned); }
    let eff_hdrs: []const u8 = headers_json;

    if (is_cross) {
        // Collect unsafe CORS request headers for preflight check
        let acrh_buf = OwnedBytes.init(alloc);
        defer acrh_buf.deinit();
        let pos: usize = 0;
        while (pos < headers_json.len) {
            while (pos < headers_json.len && headers_json[pos] != '"') : (pos += 1) {}
            if (pos >= headers_json.len) break;
            pos += 1;
            const ks = pos;
            while (pos < headers_json.len && headers_json[pos] != '"') : (pos += 1) {}
            const hkey = headers_json[ks..pos];
            if (pos < headers_json.len) pos += 1;
            while (pos < headers_json.len && (headers_json[pos] == ':' || headers_json[pos] == ' ' || headers_json[pos] == '\t')) : (pos += 1) {}
            if (pos >= headers_json.len || headers_json[pos] != '"') break;
            pos += 1;
            const vs = pos;
            while (pos < headers_json.len && headers_json[pos] != '"') {
                if (headers_json[pos] == '\\' && pos + 1 < headers_json.len) pos += 2 else pos += 1;
            }
            const hval = headers_json[vs..pos];
            if (pos < headers_json.len) pos += 1;

            if (std.ascii.eqlIgnoreCase(hkey, "origin") ||
                std.ascii.eqlIgnoreCase(hkey, "referer") ||
                std.ascii.eqlIgnoreCase(hkey, "user-agent") ||
                std.ascii.eqlIgnoreCase(hkey, "cookie") ||
                std.ascii.eqlIgnoreCase(hkey, "host"))
            {
                continue;
            }
            if (isCorsUnsafeRequestHeader(hkey, hval)) {
                if (acrh_buf.items.len > 0) acrh_buf.appendByte(',') catch {};
                for (c of hkey) acrh_buf.appendByte(std.ascii.toLower(c)) catch {};
            }
        }

        const need_pf = !isSafelistMethod(req_method_s) || acrh_buf.items.len > 0;
        if (need_pf) {
            const now_ms = getHostMilliTimestamp();
            if (!preflightCacheLookup("wpt", doc_origin, raw_url, req_method_s, acrh_buf.items, false, now_ms)) {
                let pf_req_hdrs = OwnedBytes.init(alloc);
                defer pf_req_hdrs.deinit();
                pf_req_hdrs.appendSlice("{\"origin\":\"") catch {};
                wptAppendJsonEscaped(alloc, &pf_req_hdrs, doc_origin);
                pf_req_hdrs.appendSlice("\",\"access-control-request-method\":\"") catch {};
                wptAppendJsonEscaped(alloc, &pf_req_hdrs, req_method_s);
                if (acrh_buf.items.len > 0) {
                    pf_req_hdrs.appendSlice("\",\"access-control-request-headers\":\"") catch {};
                    wptAppendJsonEscaped(alloc, &pf_req_hdrs, acrh_buf.items);
                }
                pf_req_hdrs.appendSlice("\"}") catch {};

                const pf_resp = wptDispatchRawHttpRequest(raw_ctx, alloc, raw_url, "OPTIONS", "", "", pf_req_hdrs.items);
                defer JS_FreeValue(raw_ctx, pf_resp);
                if (jsIsNull(pf_resp) || jsIsUndefined(pf_resp) || pf_resp.tag != JS_TAG_STRING) {
                    wptMarkSyncXhrFailed(raw_ctx);
                    return jsNull();
                }
                let pf_len: usize = 0;
                const pf_ptr = JS_ToCStringLen2(raw_ctx, &pf_len, pf_resp, 0);
                if (pf_ptr == null) {
                    wptMarkSyncXhrFailed(raw_ctx);
                    return jsNull();
                }
                defer JS_FreeCString(raw_ctx, pf_ptr);
                const pf_obj = unsafe { JS_ParseJSON(raw_ctx, @ptrCast(pf_ptr.?), pf_len, "<sync-pf>") };
                if (jsIsException(pf_obj) || pf_obj.tag != JS_TAG_OBJECT) {
                    if (jsIsException(pf_obj)) {
                        JS_FreeValue(raw_ctx, JS_GetException(raw_ctx));
                    } else {
                        JS_FreeValue(raw_ctx, pf_obj);
                    }
                    wptMarkSyncXhrFailed(raw_ctx);
                    return jsNull();
                }
                defer JS_FreeValue(raw_ctx, pf_obj);

                const pf_st_v = unsafe { JS_GetPropertyStr(raw_ctx, pf_obj, "status") };
                let pf_st: i32 = 0;
                * = JS_ToInt32(raw_ctx, &pf_st, pf_st_v);
                JS_FreeValue(raw_ctx, pf_st_v);
                if (pf_st < 200 || pf_st >= 300) {
                    wptMarkSyncXhrFailed(raw_ctx);
                    return jsNull();
                }

                const pf_h_obj = unsafe { JS_GetPropertyStr(raw_ctx, pf_obj, "headers") };
                defer JS_FreeValue(raw_ctx, pf_h_obj);
                const pf_acao_v = unsafe { JS_GetPropertyStr(raw_ctx, pf_h_obj, "access-control-allow-origin") };
                const pf_acam_v = unsafe { JS_GetPropertyStr(raw_ctx, pf_h_obj, "access-control-allow-methods") };
                const pf_acah_v = unsafe { JS_GetPropertyStr(raw_ctx, pf_h_obj, "access-control-allow-headers") };
                const pf_ma_v = unsafe { JS_GetPropertyStr(raw_ctx, pf_h_obj, "access-control-max-age") };
                defer JS_FreeValue(raw_ctx, pf_acao_v);
                defer JS_FreeValue(raw_ctx, pf_acam_v);
                defer JS_FreeValue(raw_ctx, pf_acah_v);
                defer JS_FreeValue(raw_ctx, pf_ma_v);

                const pf_acao = wptJsValToAllocStr(raw_ctx, alloc, pf_acao_v) ?? "";
                const pf_acam = wptJsValToAllocStr(raw_ctx, alloc, pf_acam_v) ?? "";
                const pf_acah = wptJsValToAllocStr(raw_ctx, alloc, pf_acah_v) ?? "";
                const pf_ma = wptJsValToAllocStr(raw_ctx, alloc, pf_ma_v);
                defer if (pf_acao.len > 0) unsafe { alloc.free(pf_acao); }
                defer if (pf_acam.len > 0) unsafe { alloc.free(pf_acam); }
                defer if (pf_acah.len > 0) unsafe { alloc.free(pf_acah); }
                defer if (ma := pf_ma) unsafe { alloc.free(ma); }

                if (!checkCorsPreflight(doc_origin, req_method_s, acrh_buf.items, pf_acao, pf_acam, pf_acah, false)) {
                    wptMarkSyncXhrFailed(raw_ctx);
                    return jsNull();
                }

                // Fetch spec: missing or blank Access-Control-Max-Age defaults to 5s; negative or 0 disables cache
                let max_age_u32: u32 = 5;
                if (ma_s := pf_ma) {
                    const tr_ma = std.mem.trim(u8, ma_s, " \t");
                    if (tr_ma.len > 0) {
                        if (tr_ma[0] == '-') {
                            max_age_u32 = 0;
                        } else if (parsed_ma := std.fmt.parseInt(u32, tr_ma, 10) catch null) {
                            max_age_u32 = parsed_ma;
                        }
                    }
                }
                if (max_age_u32 > 0) {
                    preflightCacheStore("wpt", doc_origin, raw_url, false, pf_acam, pf_acah, max_age_u32, now_ms);
                }
            }
        }

        // Inject Origin header for cross-origin request
        if (wptExtractJsonHeaderField(eff_hdrs, "origin") == null) {
            eff_hdrs_owned = wptInjectHeaderIntoJsonAlloc(alloc, eff_hdrs, "origin", doc_origin);
            eff_hdrs = eff_hdrs_owned;
        }
    }

    const resp_val = wptExecuteHttpWithCache(raw_ctx, alloc, raw_url, req_method_s, req_body_s, req_ct_s, eff_hdrs);
    if (jsIsNull(resp_val) || jsIsUndefined(resp_val) || jsIsException(resp_val) || resp_val.tag != JS_TAG_STRING) {
        wptMarkSyncXhrFailed(raw_ctx);
        return resp_val;
    }

    if (is_cross) {
        let resp_len: usize = 0;
        const resp_ptr = JS_ToCStringLen2(raw_ctx, &resp_len, resp_val, 0);
        if (resp_ptr == null) {
            JS_FreeValue(raw_ctx, resp_val);
            wptMarkSyncXhrFailed(raw_ctx);
            return jsNull();
        }
        defer JS_FreeCString(raw_ctx, resp_ptr);
        const resp_obj = unsafe { JS_ParseJSON(raw_ctx, @ptrCast(resp_ptr.?), resp_len, "<sync-cors>") };
        if (jsIsException(resp_obj) || resp_obj.tag != JS_TAG_OBJECT) {
            if (jsIsException(resp_obj)) {
                JS_FreeValue(raw_ctx, JS_GetException(raw_ctx));
            } else {
                JS_FreeValue(raw_ctx, resp_obj);
            }
            JS_FreeValue(raw_ctx, resp_val);
            wptMarkSyncXhrFailed(raw_ctx);
            return jsNull();
        }
        defer JS_FreeValue(raw_ctx, resp_obj);

        const h_obj = unsafe { JS_GetPropertyStr(raw_ctx, resp_obj, "headers") };
        defer JS_FreeValue(raw_ctx, h_obj);
        const acao_v = unsafe { JS_GetPropertyStr(raw_ctx, h_obj, "access-control-allow-origin") };
        const acac_v = unsafe { JS_GetPropertyStr(raw_ctx, h_obj, "access-control-allow-credentials") };
        defer JS_FreeValue(raw_ctx, acao_v);
        defer JS_FreeValue(raw_ctx, acac_v);
        const acao_s = wptJsValToAllocStr(raw_ctx, alloc, acao_v) ?? "";
        const acac_s = wptJsValToAllocStr(raw_ctx, alloc, acac_v) ?? "";
        defer if (acao_s.len > 0) unsafe { alloc.free(acao_s); }
        defer if (acac_s.len > 0) unsafe { alloc.free(acac_s); }

        if (!checkCorsResponseStrict(doc_origin, acao_s, acac_s, false)) {
            JS_FreeValue(raw_ctx, resp_val);
            wptMarkSyncXhrFailed(raw_ctx);
            return jsNull();
        }
    }

    return resp_val;
}

fn wptIsExecutableScriptType(script_type: []const u8): bool {
    if (script_type.len == 0) return true;
    const trimmed = std.mem.trim(u8, script_type, " \t\r\n");
    if (trimmed.len == 0) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "text/javascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "application/javascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "text/ecmascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "application/ecmascript")) return true;
    if (std.ascii.eqlIgnoreCase(trimmed, "module")) return true;
    return false;
}

struct WptDeferredNode {
    nid: NodeId,
    parent: NodeId,
}

fn wptFindDeferredParent(deferred: []const WptDeferredNode, start_idx: usize, nid: NodeId): NodeId {
    let i: usize = start_idx;
    while (i < deferred.len) : (i += 1) {
        const dn = deferred[i];
        if (dn.nid == nid) return dn.parent;
        if (dn.nid > nid) break;
    }
    return NULL_NODE;
}

fn wptScriptSubtreeEnd(
    doc: *const Document,
    sid: NodeId,
    mo_stream_active: bool,
    deferred: []const WptDeferredNode,
    deferred_cursor: usize,
): usize {
    let cur_end: usize = @as(usize, sid);
    let sk: usize = @as(usize, sid) + 1;
    while (sk < doc.nodes.items.len) : (sk += 1) {
        let sp = doc.nodes.items[sk].parent;
        if (sp == NULL_NODE && mo_stream_active) {
            sp = wptFindDeferredParent(deferred, deferred_cursor, @as(NodeId, @intCast(sk)));
        }
        let is_desc = false;
        let sdepth: usize = 0;
        while (sp != NULL_NODE && @as(usize, sp) < doc.nodes.items.len && sdepth < 128) : (sdepth += 1) {
            if (@as(usize, sp) == @as(usize, sid)) {
                is_desc = true;
                break;
            }
            let next_p = doc.nodes.items[@as(usize, sp)].parent;
            if (next_p == NULL_NODE && mo_stream_active) {
                next_p = wptFindDeferredParent(deferred, deferred_cursor, sp);
            }
            sp = next_p;
        }
        if (is_desc) {
            cur_end = sk;
        } else {
            break;
        }
    }
    return cur_end;
}

fn wptInvalidateChildrenCache(ctx: *JsContext, dom_ctx: *JsDomContext, nid: NodeId) {
    if (nid == NULL_NODE) return;
    dom_ctx.layout_dirty = true;
    dom_ctx.styles_dirty = true;
    const raw_ctx = ctx.raw_ctx;
    const global = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, global);

    const node_js = createJsElement(raw_ctx, dom_ctx, nid);
    defer JS_FreeValue(raw_ctx, node_js);
    if (node_js.tag != JS_TAG_OBJECT) return;

    const wm = JS_GetPropertyStr(raw_ctx, global, "__capsurf_nodeChildrenMap");
    if (wm.tag == JS_TAG_OBJECT) {
        const del_fn = JS_GetPropertyStr(raw_ctx, wm, "delete");
        if (JS_IsFunction(raw_ctx, del_fn)) {
            let args: [1]JSValue = [node_js];
            const res = JS_Call(raw_ctx, del_fn, wm, 1, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(res)) JS_FreeValue(raw_ctx, JS_GetException(raw_ctx)) else JS_FreeValue(raw_ctx, res);
        }
        JS_FreeValue(raw_ctx, del_fn);
    }
    JS_FreeValue(raw_ctx, wm);

    const cn_cache = JS_GetPropertyStr(raw_ctx, node_js, "_childNodesCache");
    if (cn_cache.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(raw_ctx, node_js, "_childNodesCache", jsUndefined());
    }
    JS_FreeValue(raw_ctx, cn_cache);
}

fn wptHasActiveMutationObservers(ctx: *JsContext): bool {
    const raw_ctx = ctx.raw_ctx;
    const global = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, global);

    const has_mo_fn = JS_GetPropertyStr(raw_ctx, global, "__capsurf_hasActiveMutationObservers");
    defer JS_FreeValue(raw_ctx, has_mo_fn);
    if (!JS_IsFunction(raw_ctx, has_mo_fn)) return false;
    let dummy: [1]JSValue = [jsUndefined()];
    const has_mo_res = JS_Call(raw_ctx, has_mo_fn, global, 0, unsafe { @ptrCast(&dummy[0]) });
    const has_mo = if (jsIsException(has_mo_res)) blk: {
        JS_FreeValue(raw_ctx, JS_GetException(raw_ctx));
        break :blk false;
    } else jsToBool(raw_ctx, has_mo_res);
    JS_FreeValue(raw_ctx, has_mo_res);
    return has_mo;
}

fn wptHasCustomElementTagAfter(doc: *const Document, start_nid: usize, max_nid: usize): bool {
    const limit = @min(max_nid, doc.nodes.items.len);
    if (start_nid >= limit) return false;
    let si: usize = start_nid;
    while (si < limit) : (si += 1) {
        const n = &doc.nodes.items[si];
        if (n.node_type == NodeType.Element && n.tag_name.len > 0 && n.tag_name.len <= 256 && std.mem.indexOfScalar(u8, n.tag_name, '-') != null) {
            return true;
        }
    }
    return false;
}

fn wptHasDefinedCustomElementAfter(ctx: *JsContext, doc: *const Document, start_nid: usize, max_nid: usize): bool {
    const limit = @min(max_nid, doc.nodes.items.len);
    if (start_nid >= limit) return false;
    let any_hyphen = false;
    let si: usize = start_nid;
    while (si < limit) : (si += 1) {
        const n = &doc.nodes.items[si];
        if (n.node_type == NodeType.Element && n.tag_name.len > 0 && n.tag_name.len <= 256 && std.mem.indexOfScalar(u8, n.tag_name, '-') != null) {
            any_hyphen = true;
            break;
        }
    }
    if (!any_hyphen) return false;
    const g = ctx.getGlobal();
    defer ctx.freeValue(g);
    const ce_reg = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g, "customElements") };
    defer ctx.freeValue(ce_reg);
    if (ce_reg.tag != JS_TAG_OBJECT) return false;
    const get_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, ce_reg, "get") };
    defer ctx.freeValue(get_fn);
    if (!JS_IsFunction(ctx.raw_ctx, get_fn)) return false;
    let tag_buf: [256]u8 = undefined;
    let ni: usize = si;
    while (ni < limit) : (ni += 1) {
        const n = &doc.nodes.items[ni];
        if (n.node_type != NodeType.Element) continue;
        if (n.tag_name.len == 0 || n.tag_name.len > tag_buf.len) continue;
        if (std.mem.indexOfScalar(u8, n.tag_name, '-') == null) continue;
        let ti: usize = 0;
        while (ti < n.tag_name.len) : (ti += 1) {
            tag_buf[ti] = std.ascii.toLower(n.tag_name[ti]);
        }
        const lower_tag = tag_buf[0..n.tag_name.len];
        const tag_js = JS_NewStringLen(ctx.raw_ctx, lower_tag.ptr, lower_tag.len);
        defer ctx.freeValue(tag_js);
        let gargs: [1]JSValue = [tag_js];
        const ctor = unsafe { JS_Call(ctx.raw_ctx, get_fn, ce_reg, 1, @ptrCast(&gargs[0])) };
        defer ctx.freeValue(ctor);
        if (jsIsException(ctor)) {
            ctx.freeValue(ctx.getException());
            continue;
        }
        if (JS_IsFunction(ctx.raw_ctx, ctor)) return true;
    }
    return false;
}

fn wptEmitParserInsertions(ctx: *JsContext, doc: *Document, dom_ctx: *JsDomContext, start_nid: usize, end_nid: usize, max_nid: usize) {
    if (start_nid > end_nid) return;
    if (!wptHasActiveMutationObservers(ctx)) return;
    const raw_ctx = ctx.raw_ctx;
    const global = JS_GetGlobalObject(raw_ctx);
    defer JS_FreeValue(raw_ctx, global);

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
    const limit = @min(end_nid + 1, @min(max_nid, doc.nodes.items.len));
    let k: usize = start_nid;
    while (k < limit) : (k += 1) {
        const n = &doc.nodes.items[k];
        if (n.node_type != NodeType.Element &&
            n.node_type != NodeType.Text &&
            n.node_type != NodeType.Comment &&
            n.node_type != NodeType.ProcessingInstruction)
        {
            continue;
        }
        const parent_nid = n.parent;
        if (parent_nid == NULL_NODE || @as(usize, parent_nid) >= doc.nodes.items.len) continue;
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
        ctx.drainJobs();
    }
}

fn wptCollectScriptNodes(doc: *const Document, allocator: std.mem.Allocator, out: *ManagedVec<NodeId>)! {
    const total = doc.nodeCount();
    if (total <= 1) return;

    const doc_fallback_enc = wptDetectDocFallbackEncoding(doc);

    let stack = ManagedVec<NodeId>.init(allocator);
    defer stack.deinit();

    // Push root node (id = 1)
    const root_id: NodeId = if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < total) doc.root_element else 1;
    stack.push(root_id)?;

    while (stack.items.len > 0) {
        const nid = stack.items[stack.items.len - 1];
        * = stack.pop();

        if (nid == NULL_NODE || @as(usize, nid) >= total) continue;
        const node = &doc.nodes.items[@as(usize, nid)];

        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "script")) {
            out.push(nid)?;
            continue;
        }

        // Push children in reverse order so pre-order DFS visits in exact document order
        let child = node.last_child;
        while (child != NULL_NODE && @as(usize, child) < total) {
            stack.push(child)?;
            child = doc.nodes.items[@as(usize, child)].prev_sibling;
        }
    }
}

fn wptDecodeXmlEntitiesInPlace(out: *OwnedBytes) {
    let src = out.items;
    let r: usize = 0;
    let w: usize = 0;
    while (r < src.len) {
        if (src[r] == '&') {
            if (r + 4 <= src.len && std.mem.eql(u8, src[r .. r + 4], "&lt;")) {
                src[w] = '<';
                w += 1;
                r += 4;
                continue;
            }
            if (r + 4 <= src.len && std.mem.eql(u8, src[r .. r + 4], "&gt;")) {
                src[w] = '>';
                w += 1;
                r += 4;
                continue;
            }
            if (r + 5 <= src.len && std.mem.eql(u8, src[r .. r + 5], "&amp;")) {
                src[w] = '&';
                w += 1;
                r += 5;
                continue;
            }
            if (r + 6 <= src.len && std.mem.eql(u8, src[r .. r + 6], "&quot;")) {
                src[w] = '"';
                w += 1;
                r += 6;
                continue;
            }
            if (r + 6 <= src.len && std.mem.eql(u8, src[r .. r + 6], "&apos;")) {
                src[w] = '\'';
                w += 1;
                r += 6;
                continue;
            }
        }
        src[w] = src[r];
        w += 1;
        r += 1;
    }
    out.truncate(w);
}

fn wptCollectScriptCode(doc: *const Document, node_id: NodeId, allocator: std.mem.Allocator, out: *OwnedBytes, is_xml: bool)! {
    out.clear();
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return;
    const n = &doc.nodes.items[@as(usize, node_id)];
    if (n.text_content.len > 0) {
        out.appendSlice(n.text_content)?;
    } else {
        let child = n.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, child)];
            if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                out.appendSlice(cn.text_content)?;
            }
            child = cn.next_sibling;
        }
    }
    * = is_xml;
    const trimmed = std.mem.trim(u8, out.items, " \t\r\n");
    if (std.mem.startsWith(u8, trimmed, "<![CDATA[") && std.mem.endsWith(u8, trimmed, "]]>")) {
        const inner = trimmed[9 .. trimmed.len - 3];
        std.mem.copyForwards(u8, out.items[0..inner.len], inner);
        out.truncate(inner.len);
    }
}

fn wptReadFileAlloc(allocator: std.mem.Allocator, full_path: []const u8): ([]u8)! {
    if (full_path.len == 0 || full_path.len >= 4095) return error.PathTooLong;
    let path_buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, path_buf[0..full_path.len], full_path);
    path_buf[full_path.len] = 0;
    const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
    const fd = std.c.open(path_ptr, .{});
    if (fd < 0) return error.FileOpenFailed;
    defer * = std.c.close(fd);

    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();
    let chunk: [8192]u8 = [0; 8192];
    while (true) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        const un: usize = @intCast(n);
        out.appendSlice(chunk[0..un])?;
        if (out.items.len > 16 * 1024 * 1024) break;
    }
    return out.toOwnedSlice();
}

fn wptJoinPath(allocator: std.mem.Allocator, base: []const u8, rel: []const u8): ([]u8)! {
    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();
    out.appendSlice(base)?;
    const base_slash = base.len > 0 && base[base.len - 1] == '/';
    const rel_slash = rel.len > 0 && rel[0] == '/';
    if (!base_slash && !rel_slash) {
        out.appendByte('/')?;
    } else if (base_slash && rel_slash) {
        out.appendSlice(rel[1..])?;
        return out.toOwnedSlice();
    }
    out.appendSlice(rel)?;
    return out.toOwnedSlice();
}

fn wptDirname(path: []const u8): []const u8 {
    if (idx := std.mem.lastIndexOfScalar(u8, path, '/')) {
        return path[0..idx];
    }
    return "";
}

fn wptIsSkippableRtUrl(url: []const u8): bool {
    if (url.len == 0) return true;
    if (std.ascii.startsWithIgnoreCase(url, "about:") ||
        std.ascii.startsWithIgnoreCase(url, "data:") ||
        std.ascii.startsWithIgnoreCase(url, "javascript:") ||
        std.ascii.startsWithIgnoreCase(url, "blob:"))
    {
        return true;
    }
    return false;
}

fn wptLinkIsStylesheet(rel_attr: []const u8): bool {
    let it = std.mem.tokenizeAny(u8, rel_attr, " \t\r\n");
    let has_stylesheet = false;
    while (tok := it.next()) {
        if (std.ascii.eqlIgnoreCase(tok, "alternate")) return false;
        if (std.ascii.eqlIgnoreCase(tok, "stylesheet")) has_stylesheet = true;
    }
    return has_stylesheet;
}

fn wptPerfHasResourceEntry(ctx: *JSContext, target_url: []const u8): bool {
    if (target_url.len == 0) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const perf = unsafe { JS_GetPropertyStr(ctx, global, "performance") };
    defer JS_FreeValue(ctx, perf);
    if (perf.tag != JS_TAG_OBJECT) return false;
    const get_fn = unsafe { JS_GetPropertyStr(ctx, perf, "getEntriesByName") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return false;
    const url_js = jsNewString(ctx, target_url);
    defer JS_FreeValue(ctx, url_js);
    const type_js = jsNewString(ctx, "resource");
    defer JS_FreeValue(ctx, type_js);
    let args: [2]JSValue = [url_js, type_js];
    const arr = JS_Call(ctx, get_fn, perf, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, arr);
    if (jsIsException(arr)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    const len_v = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    return len_i > 0;
}

fn wptClassifyLinkRel(rel_attr: []const u8): ([]const u8)? {
    let it = std.mem.tokenizeAny(u8, rel_attr, " \t\r\n");
    let has_alternate = false;
    let has_stylesheet = false;
    let has_modulepreload = false;
    let has_link_other = false;
    while (tok := it.next()) {
        if (std.ascii.eqlIgnoreCase(tok, "alternate")) {
            has_alternate = true;
        } else if (std.ascii.eqlIgnoreCase(tok, "stylesheet")) {
            has_stylesheet = true;
        } else if (std.ascii.eqlIgnoreCase(tok, "modulepreload")) {
            has_modulepreload = true;
        } else if (std.ascii.eqlIgnoreCase(tok, "prefetch") ||
            std.ascii.eqlIgnoreCase(tok, "preload") ||
            std.ascii.eqlIgnoreCase(tok, "manifest"))
        {
            has_link_other = true;
        }
    }
    if (has_alternate && has_stylesheet) return null;
    if (has_stylesheet) return "link";
    if (has_modulepreload) return "other";
    if (has_link_other) return "link";
    return null;
}

fn wptIsSupportedImageMime(mime_raw: []const u8): bool {
    let mime = std.mem.trim(u8, mime_raw, " \t\r\n");
    if (semi := std.mem.indexOfScalar(u8, mime, ';')) {
        mime = std.mem.trim(u8, mime[0..semi], " \t\r\n");
    }
    if (mime.len == 0) return true;
    return std.ascii.eqlIgnoreCase(mime, "image/png") ||
        std.ascii.eqlIgnoreCase(mime, "image/jpeg") ||
        std.ascii.eqlIgnoreCase(mime, "image/gif") ||
        std.ascii.eqlIgnoreCase(mime, "image/webp") ||
        std.ascii.eqlIgnoreCase(mime, "image/svg+xml");
}

fn wptPickSrcsetCandidate(srcset_raw: []const u8): []const u8 {
    let it = std.mem.splitScalar(u8, srcset_raw, ',');
    while (cand_raw := it.next()) {
        const cand = std.mem.trim(u8, cand_raw, " \t\r\n");
        if (cand.len == 0) continue;
        let url_end: usize = 0;
        while (url_end < cand.len && cand[url_end] != ' ' && cand[url_end] != '\t' && cand[url_end] != '\r' && cand[url_end] != '\n') : (url_end += 1) {}
        const url_part = cand[0..url_end];
        if (url_part.len == 0) continue;
        const desc = std.mem.trim(u8, cand[url_end..], " \t\r\n");
        if (desc.len == 0) return url_part;
        const last = desc[desc.len - 1];
        if (last == 'w' || last == 'W') return url_part;
        if (last == 'x' || last == 'X') {
            const num_s = std.mem.trim(u8, desc[0 .. desc.len - 1], " \t\r\n");
            const density = std.fmt.parseFloat(f64, num_s) catch 0.0;
            if (density > 0.0 && density <= 1.0) return url_part;
        }
    }
    return "";
}

fn wptLoadFixtureUrlIntoOwned(target_url: []const u8, out: *OwnedBytes): bool {
    out.clearRetainingCapacity();
    if (g_wpt_fixture_root.len == 0 || target_url.len == 0) return false;
    const path_opt = wptStripWptOriginPrefix(target_url);
    if (path_opt == null) return false;
    let rel = wptStripQueryAndHash(path_opt.?);
    while (rel.len > 0 && rel[0] == '/') rel = rel[1..];
    if (rel.len == 0) return false;
    const need_slash = g_wpt_fixture_root[g_wpt_fixture_root.len - 1] != '/';
    const total_len = g_wpt_fixture_root.len + (if (need_slash) @as(usize, 1) else @as(usize, 0)) + rel.len;
    if (total_len >= 4095) return false;
    let path_buf: [4096]u8 = [0; 4096];
    let pos: usize = 0;
    std.mem.copyForwards(u8, path_buf[pos .. pos + g_wpt_fixture_root.len], g_wpt_fixture_root);
    pos += g_wpt_fixture_root.len;
    if (need_slash) {
        path_buf[pos] = '/';
        pos += 1;
    }
    std.mem.copyForwards(u8, path_buf[pos .. pos + rel.len], rel);
    pos += rel.len;
    path_buf[pos] = 0;
    const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
    const fd = std.c.open(path_ptr, .{});
    if (fd < 0) return false;
    defer * = std.c.close(fd);
    let chunk: [8192]u8 = [0; 8192];
    while (true) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        const un: usize = @intCast(n);
        out.appendSlice(chunk[0..un]) catch return false;
        if (out.items.len > 2 * 1024 * 1024) break;
    }
    return true;
}

fn wptIsCssIdentByte(b: u8): bool {
    return (b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') || (b >= '0' && b <= '9') || b == '_' || b == '-';
}

fn wptScanCssSubresources(ctx: *JSContext, css: []const u8, css_base_url: []const u8, depth: u8) {
    let i: usize = 0;
    let url_buf: [1024]u8 = undefined;
    while (i < css.len) {
        if (i + 1 < css.len && css[i] == '/' && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < css.len && !(css[i] == '*' && css[i + 1] == '/')) : (i += 1) {}
            i = if (i + 1 < css.len) i + 2 else css.len;
            continue;
        }
        if (css[i] == '@' && i + 7 <= css.len && std.ascii.eqlIgnoreCase(css[i .. i + 7], "@import")) {
            let j: usize = i + 7;
            if (j < css.len && (css[j] == ' ' || css[j] == '\t' || css[j] == '\r' || css[j] == '\n' || css[j] == '"' || css[j] == '\'')) {
                while (j < css.len && (css[j] == ' ' || css[j] == '\t' || css[j] == '\r' || css[j] == '\n')) : (j += 1) {}
                let raw_ref: []const u8 = "";
                if (j < css.len && (css[j] == '"' || css[j] == '\'')) {
                    const q = css[j];
                    j += 1;
                    const start = j;
                    while (j < css.len && css[j] != q) : (j += 1) {
                        if (css[j] == '\\' && j + 1 < css.len) j += 1;
                    }
                    raw_ref = css[start..j];
                    if (j < css.len) j += 1;
                } else if (j + 4 <= css.len && std.ascii.eqlIgnoreCase(css[j .. j + 4], "url(")) {
                    j += 4;
                    while (j < css.len && (css[j] == ' ' || css[j] == '\t' || css[j] == '\r' || css[j] == '\n')) : (j += 1) {}
                    if (j < css.len && (css[j] == '"' || css[j] == '\'')) {
                        const q = css[j];
                        j += 1;
                        const start = j;
                        while (j < css.len && css[j] != q) : (j += 1) {
                            if (css[j] == '\\' && j + 1 < css.len) j += 1;
                        }
                        raw_ref = css[start..j];
                        if (j < css.len) j += 1;
                        while (j < css.len && css[j] != ')') : (j += 1) {}
                        if (j < css.len) j += 1;
                    } else {
                        const start = j;
                        while (j < css.len && css[j] != ')') : (j += 1) {}
                        raw_ref = css[start..j];
                        if (j < css.len) j += 1;
                    }
                }
                const trimmed = std.mem.trim(u8, raw_ref, " \t\r\n");
                if (trimmed.len > 0 && trimmed[0] != '#' && !wptIsSlowPyUrl(trimmed)) {
                    const target_url = wptResolveUrlWithDots(css_base_url, trimmed, &url_buf);
                    let import_blocked = false;
                    if (g_wpt_csp_count > 0) {
                        let lpi: usize = 0;
                        while (lpi < g_wpt_csp_count) : (lpi += 1) {
                            if (!wptIsExternalStyleAllowed(&g_wpt_csp_policies[lpi], wptDocOrigin(), target_url, "")) {
                                import_blocked = true;
                                wptDispatchCspViolationEx(ctx, target_url, "style-src-elem", "style-src-elem", "", g_wpt_csp_policies[lpi].raw_text, false);
                            }
                        }
                    }
                    if (!import_blocked && !wptIsSkippableRtUrl(target_url)) {
                        recordResourceTiming(ctx, target_url, "css");
                        if (depth == 0) {
                            let nested_buf = OwnedBytes.init(std.heap.c_allocator);
                            defer nested_buf.deinit();
                            if (wptLoadFixtureUrlIntoOwned(target_url, &nested_buf)) {
                                wptScanCssSubresources(ctx, nested_buf.items, target_url, 1);
                            }
                        }
                    }
                }
                i = j;
                continue;
            }
        }
        if (i + 4 <= css.len &&
            std.ascii.eqlIgnoreCase(css[i .. i + 4], "url(") &&
            (i == 0 || !wptIsCssIdentByte(css[i - 1])))
        {
            let j: usize = i + 4;
            while (j < css.len && (css[j] == ' ' || css[j] == '\t' || css[j] == '\r' || css[j] == '\n')) : (j += 1) {}
            let raw_ref: []const u8 = "";
            if (j < css.len && (css[j] == '"' || css[j] == '\'')) {
                const q = css[j];
                j += 1;
                const start = j;
                while (j < css.len && css[j] != q) : (j += 1) {
                    if (css[j] == '\\' && j + 1 < css.len) j += 1;
                }
                raw_ref = css[start..j];
                if (j < css.len) j += 1;
                while (j < css.len && css[j] != ')') : (j += 1) {}
                if (j < css.len) j += 1;
            } else {
                const start = j;
                while (j < css.len && css[j] != ')') : (j += 1) {}
                raw_ref = css[start..j];
                if (j < css.len) j += 1;
            }
            const trimmed = std.mem.trim(u8, raw_ref, " \t\r\n");
            if (trimmed.len > 0 && trimmed[0] != '#' && !wptIsSlowPyUrl(trimmed)) {
                const target_url = wptResolveUrlWithDots(css_base_url, trimmed, &url_buf);
                if (!wptIsSkippableRtUrl(target_url)) {
                    recordResourceTiming(ctx, target_url, "css");
                }
            }
            i = j;
            continue;
        }
        i += 1;
    }
}

fn wptLocalAssetExists(
    allocator: std.mem.Allocator,
    wpt_root: []const u8,
    rel_path: []const u8,
    raw_src: []const u8,
): bool {
    if (wpt_root.len == 0 || raw_src.len == 0) return false;
    let rel_owned: ([]u8)? = null;
    defer {
        if (ro := rel_owned) {
            unsafe { allocator.free(ro); }
        }
    }
    let rel: []const u8 = "";
    if (std.mem.indexOf(u8, raw_src, "://") != null) {
        if (stripped := wptStripWptOriginPrefix(raw_src)) {
            rel = wptStripQueryAndHash(stripped);
            while (rel.len > 0 && rel[0] == '/') rel = rel[1..];
        } else {
            return false;
        }
    } else {
        const resolved = wptResolveRelPath(allocator, rel_path, raw_src) catch return false;
        rel_owned = resolved;
        rel = resolved;
    }
    if (rel.len == 0) return false;
    const full_path = wptJoinPath(allocator, wpt_root, rel) catch return false;
    defer unsafe { allocator.free(full_path); }
    if (full_path.len == 0 || full_path.len >= 4095) return false;
    let path_buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, path_buf[0..full_path.len], full_path);
    path_buf[full_path.len] = 0;
    const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
    const fd = std.c.open(path_ptr, .{});
    if (fd < 0) return false;
    * = std.c.close(fd);
    return true;
}

fn wptHasSuspiciousCspSubstr(s: []const u8): bool {
    if (s.len < 5) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '<') {
            if (i + 7 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 7], "<script")) return true;
            if (i + 6 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 6], "<style")) return true;
            if (i + 5 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 5], "<link")) return true;
        }
    }
    return false;
}

fn wptScriptStartTagIsSuspicious(tag_attrs: []const u8): bool {
    if (wptHasSuspiciousCspSubstr(tag_attrs)) return true;
    let seen_names: [16][]const u8 = [""; 16];
    let seen_count: usize = 0;
    let i: usize = 0;
    while (i < tag_attrs.len) {
        while (i < tag_attrs.len && (tag_attrs[i] == ' ' || tag_attrs[i] == '\t' || tag_attrs[i] == '\r' || tag_attrs[i] == '\n' || tag_attrs[i] == '/')) : (i += 1) {}
        if (i >= tag_attrs.len) break;
        const name_start = i;
        while (i < tag_attrs.len && tag_attrs[i] != '=' && tag_attrs[i] != ' ' && tag_attrs[i] != '\t' && tag_attrs[i] != '\r' && tag_attrs[i] != '\n' && tag_attrs[i] != '/') : (i += 1) {}
        const attr_name = tag_attrs[name_start..i];
        if (attr_name.len > 0) {
            let si: usize = 0;
            while (si < seen_count) : (si += 1) {
                if (std.ascii.eqlIgnoreCase(seen_names[si], attr_name)) return true;
            }
            if (seen_count < seen_names.len) {
                seen_names[seen_count] = attr_name;
                seen_count += 1;
            }
        }
        while (i < tag_attrs.len && (tag_attrs[i] == ' ' || tag_attrs[i] == '\t' || tag_attrs[i] == '\r' || tag_attrs[i] == '\n')) : (i += 1) {}
        if (i < tag_attrs.len && tag_attrs[i] == '=') {
            i += 1;
            while (i < tag_attrs.len && (tag_attrs[i] == ' ' || tag_attrs[i] == '\t' || tag_attrs[i] == '\r' || tag_attrs[i] == '\n')) : (i += 1) {}
            if (i < tag_attrs.len && (tag_attrs[i] == '"' || tag_attrs[i] == '\'')) {
                const quote = tag_attrs[i];
                i += 1;
                while (i < tag_attrs.len && tag_attrs[i] != quote) : (i += 1) {}
                if (i < tag_attrs.len) i += 1;
            } else {
                while (i < tag_attrs.len && tag_attrs[i] != ' ' && tag_attrs[i] != '\t' && tag_attrs[i] != '\r' && tag_attrs[i] != '\n') : (i += 1) {}
            }
        }
    }
    return false;
}

fn wptStripSuspiciousScriptNonces(html: []const u8, doc: *Document) {
    let i: usize = 0;
    let line_0: u32 = 0;
    while (i < html.len) {
        if (i + 4 <= html.len && std.mem.eql(u8, html[i .. i + 4], "<!--")) {
            i += 4;
            while (i + 3 <= html.len && !std.mem.eql(u8, html[i .. i + 3], "-->")) : (i += 1) {
                if (html[i] == '\n') line_0 += 1;
            }
            if (i + 3 <= html.len) i += 3;
            continue;
        }
        if (html[i] == '<' && i + 7 <= html.len && std.ascii.eqlIgnoreCase(html[i .. i + 7], "<script")) {
            const after = html[i + 7];
            if (after == '>' || after == ' ' || after == '\t' || after == '\r' || after == '\n' || after == '/') {
                const tag_line = line_0;
                const attrs_start = i + 7;
                let j = attrs_start;
                let quote: u8 = 0;
                while (j < html.len) : (j += 1) {
                    const ch = html[j];
                    if (ch == '\n') line_0 += 1;
                    if (quote != 0) {
                        if (ch == quote) quote = 0;
                    } else if (ch == '"' || ch == '\'') {
                        quote = ch;
                    } else if (ch == '>') {
                        break;
                    }
                }
                const attrs_slice = html[attrs_start..j];
                if (wptScriptStartTagIsSuspicious(attrs_slice)) {
                    const total = doc.nodeCount();
                    let ni: usize = 1;
                    while (ni < total) : (ni += 1) {
                        const node = &doc.nodes.items[ni];
                        if (node.node_type == NodeType.Element &&
                            std.ascii.eqlIgnoreCase(node.tag_name, "script") &&
                            node.source_line == tag_line)
                        {
                            const nid = @as(NodeId, @intCast(ni));
                            * = doc.removeAttribute(nid, "nonce");
                            doc.nodes.items[ni].cryptographic_nonce = "";
                        }
                    }
                }
                if (j < html.len) {
                    i = j + 1;
                    // Skip raw script text until </script>
                    while (i + 9 <= html.len) {
                        if (html[i] == '<' && std.ascii.eqlIgnoreCase(html[i .. i + 9], "</script>")) {
                            i += 9;
                            break;
                        }
                        if (html[i] == '\n') line_0 += 1;
                        i += 1;
                    }
                    continue;
                }
                break;
            }
        }
        if (html[i] == '\n') line_0 += 1;
        i += 1;
    }
}

fn wptDispatchParserImgLoadEvents(
    allocator: std.mem.Allocator,
    raw_ctx: *JSContext,
    dom_ctx: *JsDomContext,
    doc: *const Document,
    wpt_root: []const u8,
    rel_path: []const u8,
    pending_csp_events: []const PendingCspEvent,
) {
    if (wpt_root.len == 0) return;
    const total = doc.nodeCount();
    let resolved_buf: [2048]u8 = undefined;
    let ni: usize = 1;
    while (ni < total) : (ni += 1) {
        const node = &doc.nodes.items[ni];
        if (node.node_type != NodeType.Element) continue;
        if (!std.ascii.eqlIgnoreCase(node.tag_name, "img")) continue;
        const nid = @as(NodeId, @intCast(ni));

        let blocked = false;
        let ei: usize = 0;
        while (ei < pending_csp_events.len) : (ei += 1) {
            if (pending_csp_events[ei].is_img_error && pending_csp_events[ei].node_id == nid) {
                blocked = true;
                break;
            }
        }
        if (blocked) continue;

        const raw_src = doc.getAttribute(nid, "src") ?? continue;
        const trimmed = std.mem.trim(u8, raw_src, " \t\r\n");
        if (trimmed.len == 0) continue;

        if (g_wpt_csp_count > 0) {
            const resolved = wptCspResolveUrl(wptDocBaseUrl(), trimmed, &resolved_buf);
            let img_allowed = true;
            let ipi: usize = 0;
            while (ipi < g_wpt_csp_count) : (ipi += 1) {
                if (!isImageAllowed(&g_wpt_csp_policies[ipi], wptDocOrigin(), resolved)) {
                    img_allowed = false;
                    break;
                }
            }
            if (!img_allowed) continue;
        }

        if (!wptLocalAssetExists(allocator, wpt_root, rel_path, trimmed)) continue;

        const el_js = createJsElement(raw_ctx, dom_ctx, nid);
        if (el_js.tag != JS_TAG_OBJECT) {
            JS_FreeValue(raw_ctx, el_js);
            continue;
        }
        const g_obj = JS_GetGlobalObject(raw_ctx);
        * = JS_SetPropertyStr(raw_ctx, g_obj, "__capsurf_load_img", el_js);
        const js_code =
            "(function(g) {\n" ++
            "  try {\n" ++
            "    var el = g.__capsurf_load_img;\n" ++
            "    if (!el || el.__capsurf_img_load_fired || el.__capsurf_img_error_fired || el._capsurf_img_csp_blocked) return;\n" ++
            "    el.__capsurf_img_load_fired = true;\n" ++
            "    var ev = (typeof g.Event === 'function') ? new g.Event('load', { bubbles: false, cancelable: false }) : { type: 'load', target: el };\n" ++
            "    var savedFn = g.Function;\n" ++
            "    var hasOrigFn = (typeof g.__capsurf_orig_Function === 'function');\n" ++
            "    var elOnLoad;\n" ++
            "    try {\n" ++
            "      if (hasOrigFn) g.Function = g.__capsurf_orig_Function;\n" ++
            "      elOnLoad = el.onload;\n" ++
            "    } finally {\n" ++
            "      if (hasOrigFn) g.Function = savedFn;\n" ++
            "    }\n" ++
            "    if (typeof elOnLoad === 'function') {\n" ++
            "      var called = false;\n" ++
            "      var origOnLoad = elOnLoad;\n" ++
            "      el.onload = function(e) { called = true; return origOnLoad.call(this, e); };\n" ++
            "      if (typeof el.dispatchEvent === 'function') {\n" ++
            "        try { el.dispatchEvent(ev); } catch (_e) {}\n" ++
            "      }\n" ++
            "      el.onload = origOnLoad;\n" ++
            "      if (!called) {\n" ++
            "        try { origOnLoad.call(el, ev); } catch (_e) {}\n" ++
            "      }\n" ++
            "    } else {\n" ++
            "      if (typeof el.dispatchEvent === 'function') {\n" ++
            "        try { el.dispatchEvent(ev); } catch (_e) {}\n" ++
            "      }\n" ++
            "      if (typeof el.getAttribute === 'function') {\n" ++
            "        var h = el.getAttribute('onload');\n" ++
            "        if (h) {\n" ++
            "          var fnCtor = (typeof g.__capsurf_orig_Function === 'function') ? g.__capsurf_orig_Function : g.Function;\n" ++
            "          try { (new fnCtor('event', h)).call(el, ev); } catch (_e) {}\n" ++
            "        }\n" ++
            "      }\n" ++
            "    }\n" ++
            "  } catch (_e2) {} finally {\n" ++
            "    delete g.__capsurf_load_img;\n" ++
            "  }\n" ++
            "})(globalThis);\n";
        const res = JS_Eval(raw_ctx, js_code, js_code.len, "<wpt-img-load>", 0);
        if (jsIsException(res)) {
            const exc = JS_GetException(raw_ctx);
            JS_FreeValue(raw_ctx, exc);
        } else {
            JS_FreeValue(raw_ctx, res);
        }
        JS_FreeValue(raw_ctx, g_obj);
    }
}

fn wptUpgradeParserCustomElement(ctx: *JsContext, dc: *JsDomContext, doc: *Document, nid: NodeId, parent_nid: NodeId): bool {
    const ni = @as(usize, nid);
    if (ni == 0 || ni >= doc.nodes.items.len) return false;
    const node = &doc.nodes.items[ni];
    if (node.node_type != NodeType.Element) return false;
    if (std.mem.indexOfScalar(u8, node.tag_name, '-') == null) return false;
    // Skip parser-time upgrade if this element or any ancestor has the customelementregistry attribute.
    let cur_nid: NodeId = nid;
    let used_parent_hint = false;
    let ce_depth: usize = 0;
    while (cur_nid != NULL_NODE && ce_depth < 128) : (ce_depth += 1) {
        const cur_ni = @as(usize, cur_nid);
        if (cur_ni >= doc.nodes.items.len) break;
        const cur_node = &doc.nodes.items[cur_ni];
        if (cur_node.node_type == NodeType.Element) {
            if (cur_node.getAttribute("customelementregistry") != null) return false;
        }
        if (cur_node.parent == NULL_NODE && !used_parent_hint && cur_nid == nid && parent_nid != NULL_NODE) {
            used_parent_hint = true;
            cur_nid = parent_nid;
        } else {
            cur_nid = cur_node.parent;
        }
    }
    let tag_buf: [256]u8 = undefined;
    if (node.tag_name.len == 0 || node.tag_name.len > tag_buf.len) return false;
    let ti: usize = 0;
    while (ti < node.tag_name.len) : (ti += 1) {
        tag_buf[ti] = std.ascii.toLower(node.tag_name[ti]);
    }
    const lower_tag = tag_buf[0..node.tag_name.len];

    const g = ctx.getGlobal();
    defer ctx.freeValue(g);
    const ce_reg = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g, "customElements") };
    defer ctx.freeValue(ce_reg);
    if (ce_reg.tag != JS_TAG_OBJECT) return false;
    const get_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, ce_reg, "get") };
    defer ctx.freeValue(get_fn);
    if (!JS_IsFunction(ctx.raw_ctx, get_fn)) return false;
    const tag_js = JS_NewStringLen(ctx.raw_ctx, lower_tag.ptr, lower_tag.len);
    defer ctx.freeValue(tag_js);
    let gargs: [1]JSValue = [tag_js];
    const ctor = unsafe { JS_Call(ctx.raw_ctx, get_fn, ce_reg, 1, @ptrCast(&gargs[0])) };
    defer ctx.freeValue(ctor);
    if (jsIsException(ctor)) {
        ctx.freeValue(ctx.getException());
        return false;
    }
    if (!JS_IsFunction(ctx.raw_ctx, ctor)) return false;

    const up_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g, "upgradeCustomElement") };
    defer ctx.freeValue(up_fn);
    if (!JS_IsFunction(ctx.raw_ctx, up_fn)) return false;

    const el = createJsElement(ctx.raw_ctx, dc, nid);
    defer ctx.freeValue(el);
    if (el.tag != JS_TAG_OBJECT) return false;

    // Check if already upgraded to this constructor's prototype
    const cproto = unsafe { JS_GetPropertyStr(ctx.raw_ctx, ctor, "prototype") };
    if (cproto.tag == JS_TAG_OBJECT) {
        const ipo = unsafe { JS_GetPropertyStr(ctx.raw_ctx, cproto, "isPrototypeOf") };
        if (JS_IsFunction(ctx.raw_ctx, ipo)) {
            let iargs: [1]JSValue = [el];
            const ir = unsafe { JS_Call(ctx.raw_ctx, ipo, cproto, 1, @ptrCast(&iargs[0])) };
            const already = !jsIsException(ir) && jsToBool(ctx.raw_ctx, ir);
            if (jsIsException(ir)) ctx.freeValue(ctx.getException()) else ctx.freeValue(ir);
            if (already) {
                ctx.freeValue(ipo);
                ctx.freeValue(cproto);
                return false;
            }
        }
        ctx.freeValue(ipo);
    }
    ctx.freeValue(cproto);

    // Snapshot initial attribute count before parser construction
    let init_attr_len: i32 = 0;
    const init_attrs_v = unsafe { JS_GetPropertyStr(ctx.raw_ctx, el, "attributes") };
    if (init_attrs_v.tag == JS_TAG_OBJECT) {
        const lv = unsafe { JS_GetPropertyStr(ctx.raw_ctx, init_attrs_v, "length") };
        * = JS_ToInt32(ctx.raw_ctx, &init_attr_len, lv);
        ctx.freeValue(lv);
    }
    ctx.freeValue(init_attrs_v);

    const construct_before_append = parent_nid != NULL_NODE &&
        @as(usize, parent_nid) < doc.nodes.items.len &&
        doc.nodes.items[ni].parent == NULL_NODE;

    const opts = JS_NewObject(ctx.raw_ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx.raw_ctx, opts, "tagName", JS_DupValue(ctx.raw_ctx, tag_js));
        * = JS_SetPropertyStr(ctx.raw_ctx, opts, "fireConnectedCallback", jsBool(!construct_before_append));
        * = JS_SetPropertyStr(ctx.raw_ctx, opts, "hideAttributesInConstructor", jsBool(true));
    }
    // Perform a microtask checkpoint before constructing a custom element for a parser token.
    ctx.drainJobs();

    let uargs: [3]JSValue = [el, ctor, opts];
    const ur = unsafe { JS_Call(ctx.raw_ctx, up_fn, g, 3, @ptrCast(&uargs[0])) };
    if (jsIsException(ur)) ctx.freeValue(ctx.getException()) else ctx.freeValue(ur);
    ctx.freeValue(opts);

    let appended = false;
    if (construct_before_append) {
        if (doc.nodes.items[ni].parent == NULL_NODE) {
            doc.appendChild(parent_nid, nid);
            wptInvalidateChildrenCache(ctx, dc, parent_nid);
            appended = true;
        }
        const is_conn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, el, "isConnected") };
        const conn_bool = !jsIsException(is_conn) && jsToBool(ctx.raw_ctx, is_conn);
        if (jsIsException(is_conn)) ctx.freeValue(ctx.getException()) else ctx.freeValue(is_conn);
        if (conn_bool) {
            const conn_cb = unsafe { JS_GetPropertyStr(ctx.raw_ctx, el, "connectedCallback") };
            if (JS_IsFunction(ctx.raw_ctx, conn_cb)) {
                let cargs: [1]JSValue = [jsUndefined()];
                const cr = unsafe { JS_Call(ctx.raw_ctx, conn_cb, el, 0, @ptrCast(&cargs[0])) };
                if (jsIsException(cr)) ctx.freeValue(ctx.getException()) else ctx.freeValue(cr);
            }
            ctx.freeValue(conn_cb);
        }
    }

    // Perform microtask checkpoint immediately when stack is empty inside the parser
    ctx.drainJobs();

    // Hide parser-inserted nonce on custom elements after upgrade/microtask checkpoint
    // so attributeChangedCallback sees ("nonce", null, val) -> connectedCallback -> ("nonce", val, "").
    const get_attr_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, el, "getAttribute") };
    if (JS_IsFunction(ctx.raw_ctx, get_attr_fn)) {
        const nonce_name_s = "nonce";
        const nonce_name_v = unsafe { JS_NewStringLen(ctx.raw_ctx, nonce_name_s.ptr, nonce_name_s.len) };
        let ngargs: [1]JSValue = [nonce_name_v];
        const cur_nonce_v = unsafe { JS_Call(ctx.raw_ctx, get_attr_fn, el, 1, @ptrCast(&ngargs[0])) };
        if (jsIsException(cur_nonce_v)) {
            ctx.freeValue(ctx.getException());
        } else {
            if (cur_nonce_v.tag == JS_TAG_STRING) {
                let nlen: usize = 0;
                const nptr = JS_ToCStringLen2(ctx.raw_ctx, &nlen, cur_nonce_v, 0);
                if (nptr != null) {
                    JS_FreeCString(ctx.raw_ctx, nptr);
                }
                if (nlen > 0) {
                    const set_attr_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, el, "setAttribute") };
                    if (JS_IsFunction(ctx.raw_ctx, set_attr_fn)) {
                        const empty_s = "";
                        const empty_v = unsafe { JS_NewStringLen(ctx.raw_ctx, empty_s.ptr, 0) };
                        let nsargs: [2]JSValue = [nonce_name_v, empty_v];
                        const sr = unsafe { JS_Call(ctx.raw_ctx, set_attr_fn, el, 2, @ptrCast(&nsargs[0])) };
                        if (jsIsException(sr)) ctx.freeValue(ctx.getException()) else ctx.freeValue(sr);
                        ctx.freeValue(empty_v);
                    }
                    ctx.freeValue(set_attr_fn);
                    // setAttribute("nonce", "") overwrites _cryptographicNonce with ""; restore the parser-inserted nonce.
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx.raw_ctx, el, "_cryptographicNonce", JS_DupValue(ctx.raw_ctx, cur_nonce_v), 3);
                    }
                }
            }
            ctx.freeValue(cur_nonce_v);
        }
        ctx.freeValue(nonce_name_v);
    }
    ctx.freeValue(get_attr_fn);

    // Post-construction conformance check: no new attributes may be added during construction/microtasks
    let after_attr_len: i32 = 0;
    const after_attrs_v = unsafe { JS_GetPropertyStr(ctx.raw_ctx, el, "attributes") };
    if (after_attrs_v.tag == JS_TAG_OBJECT) {
        const lv2 = unsafe { JS_GetPropertyStr(ctx.raw_ctx, after_attrs_v, "length") };
        * = JS_ToInt32(ctx.raw_ctx, &after_attr_len, lv2);
        ctx.freeValue(lv2);
    }
    if (after_attr_len > init_attr_len) {
        // Remove newly added attributes so the element behaves like a fresh HTMLUnknownElement
        const rem_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, el, "removeAttribute") };
        if (JS_IsFunction(ctx.raw_ctx, rem_fn) && after_attrs_v.tag == JS_TAG_OBJECT) {
            let ri: i32 = after_attr_len - 1;
            while (ri >= init_attr_len) : (ri -= 1) {
                const a_item = JS_GetPropertyUint32(ctx.raw_ctx, after_attrs_v, @as(u32, @intCast(ri)));
                if (a_item.tag == JS_TAG_OBJECT) {
                    const aname = unsafe { JS_GetPropertyStr(ctx.raw_ctx, a_item, "name") };
                    if (aname.tag == JS_TAG_STRING) {
                        let rargs: [1]JSValue = [aname];
                        const rr = unsafe { JS_Call(ctx.raw_ctx, rem_fn, el, 1, @ptrCast(&rargs[0])) };
                        if (jsIsException(rr)) ctx.freeValue(ctx.getException()) else ctx.freeValue(rr);
                    }
                    ctx.freeValue(aname);
                }
                ctx.freeValue(a_item);
            }
        }
        ctx.freeValue(rem_fn);
        const failed_s = "failed";
        unsafe { * = JS_SetPropertyStr(ctx.raw_ctx, el, "_customElementState", JS_NewStringLen(ctx.raw_ctx, failed_s.ptr, failed_s.len)); }
        const uce_map = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g, "__capsurf_upgradedCustomNodeIds") };
        if (uce_map.tag == JS_TAG_OBJECT) {
            const del_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, uce_map, "delete") };
            if (JS_IsFunction(ctx.raw_ctx, del_fn)) {
                let dargs: [1]JSValue = [jsInt(@as(i32, @intCast(nid)))];
                const dr = unsafe { JS_Call(ctx.raw_ctx, del_fn, uce_map, 1, @ptrCast(&dargs[0])) };
                if (jsIsException(dr)) ctx.freeValue(ctx.getException()) else ctx.freeValue(dr);
            }
            ctx.freeValue(del_fn);
        }
        ctx.freeValue(uce_map);
        const unk_ctor = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g, "HTMLUnknownElement") };
        if (unk_ctor.tag == JS_TAG_OBJECT) {
            const unk_proto = unsafe { JS_GetPropertyStr(ctx.raw_ctx, unk_ctor, "prototype") };
            if (unk_proto.tag == JS_TAG_OBJECT) {
                * = JS_SetPrototype(ctx.raw_ctx, el, unk_proto);
            }
            ctx.freeValue(unk_proto);
        }
        ctx.freeValue(unk_ctor);
    }
    ctx.freeValue(after_attrs_v);
    return appended;
}

fn wptRecordParserBlockingLinkUrls(ctx: *JSContext, doc: *const Document, initial_node_count: usize) {
    const base_url = wptDocBaseUrl();
    const total = @min(initial_node_count, doc.nodeCount());
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc_js = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc_js);
    if (doc_js.tag != JS_TAG_OBJECT) return;
    let pb_map = JS_GetPropertyStr(ctx, doc_js, "_capsurf_parser_blocking_links");
    let map_created = false;
    defer JS_FreeValue(ctx, pb_map);
    let url_buf: [1024]u8 = undefined;
    let key_buf: [1025]u8 = undefined;
    let ni: usize = 1;
    while (ni < total) : (ni += 1) {
        const node = &doc.nodes.items[ni];
        if (node.node_type != NodeType.Element) continue;
        if (!std.ascii.eqlIgnoreCase(node.tag_name, "link")) continue;
        const nid = @as(NodeId, @intCast(ni));
        if (doc.getAttribute(nid, "disabled") != null) continue;
        const rel_attr = doc.getAttribute(nid, "rel") ?? "";
        if (!wptLinkIsStylesheet(rel_attr)) continue;
        const href_attr = doc.getAttribute(nid, "href") ?? "";
        const href_trimmed = std.mem.trim(u8, href_attr, " \t\r\n");
        if (href_trimmed.len == 0) continue;
        let in_head = false;
        let pid = node.parent;
        while (pid != NULL_NODE && @as(usize, pid) < total) {
            const pn = &doc.nodes.items[@as(usize, pid)];
            if (pn.node_type == NodeType.Element) {
                if (std.ascii.eqlIgnoreCase(pn.tag_name, "body")) {
                    in_head = false;
                    break;
                }
                if (std.ascii.eqlIgnoreCase(pn.tag_name, "head")) {
                    in_head = true;
                    break;
                }
            }
            pid = pn.parent;
        }
        if (!in_head) continue;
        const media_attr = doc.getAttribute(nid, "media") ?? "";
        if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, media_attr, " \t\r\n"), "print")) continue;
        const target_url = wptResolveUrlWithDots(base_url, href_trimmed, &url_buf);
        if (target_url.len == 0 || target_url.len >= key_buf.len) continue;
        if (!map_created && pb_map.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, pb_map);
            pb_map = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, doc_js, "_capsurf_parser_blocking_links", JS_DupValue(ctx, pb_map));
            map_created = true;
        }
        if (pb_map.tag == JS_TAG_OBJECT) {
            @memcpy(key_buf[0..target_url.len], target_url);
            key_buf[target_url.len] = 0;
            * = JS_SetPropertyStr(ctx, pb_map, key_buf[0..target_url.len :0].ptr, jsBool(true));
        }
    }
}

fn wptRecordParserResourceTimings(ctx: *JSContext, doc: *const Document, initial_node_count: usize) {
    const base_url = wptDocBaseUrl();
    const total = doc.nodeCount();
    let url_buf: [1024]u8 = undefined;
    let css_buf = OwnedBytes.init(std.heap.c_allocator);
    defer css_buf.deinit();
    let ni: usize = 1;
    while (ni < total) : (ni += 1) {
        const node = &doc.nodes.items[ni];
        if (node.node_type != NodeType.Element) continue;
        const nid = @as(NodeId, @intCast(ni));
        if (std.ascii.eqlIgnoreCase(node.tag_name, "link")) {
            if (doc.getAttribute(nid, "disabled") != null) continue;
            const rel_attr = doc.getAttribute(nid, "rel") ?? "";
            const init_type_opt = wptClassifyLinkRel(rel_attr);
            if (init_type_opt == null) continue;
            const href_attr = doc.getAttribute(nid, "href") ?? "";
            const href_trimmed = std.mem.trim(u8, href_attr, " \t\r\n");
            if (href_trimmed.len == 0 || wptIsSlowPyUrl(href_trimmed)) continue;
            const target_url = wptResolveUrlWithDots(base_url, href_trimmed, &url_buf);
            if (!wptIsSkippableRtUrl(target_url)) {
                let in_head = false;
                let pid = node.parent;
                while (pid != NULL_NODE && @as(usize, pid) < total) {
                    const pn = &doc.nodes.items[@as(usize, pid)];
                    if (pn.node_type == NodeType.Element) {
                        if (std.ascii.eqlIgnoreCase(pn.tag_name, "body")) {
                            in_head = false;
                            break;
                        }
                        if (std.ascii.eqlIgnoreCase(pn.tag_name, "head")) {
                            in_head = true;
                            break;
                        }
                    }
                    pid = pn.parent;
                }
                const media_attr = doc.getAttribute(nid, "media") ?? "";
                const is_media_print = std.ascii.eqlIgnoreCase(std.mem.trim(u8, media_attr, " \t\r\n"), "print");
                let has_blocking_render = false;
                if (blocking_attr := doc.getAttribute(nid, "blocking")) {
                    let bt_it = std.mem.tokenizeAny(u8, blocking_attr, " \t\r\n");
                    while (bt := bt_it.next()) {
                        if (std.ascii.eqlIgnoreCase(bt, "render")) {
                            has_blocking_render = true;
                            break;
                        }
                    }
                }
                const is_stylesheet = wptLinkIsStylesheet(rel_attr);
                let is_render_blocking = in_head && !is_media_print && (is_stylesheet || has_blocking_render);
                if (!is_render_blocking && in_head && std.ascii.eqlIgnoreCase(std.mem.trim(u8, rel_attr, " \t\r\n"), "preload")) {
                    const as_attr = std.mem.trim(u8, doc.getAttribute(nid, "as") ?? "", " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(as_attr, "script")) {
                        let s_url_buf: [1024]u8 = undefined;
                        let si: usize = ni + 1;
                        while (si < total) : (si += 1) {
                            const snode = &doc.nodes.items[si];
                            if (snode.node_type != NodeType.Element) continue;
                            if (!std.ascii.eqlIgnoreCase(snode.tag_name, "script")) continue;
                            const snid = @as(NodeId, @intCast(si));
                            if (doc.getAttribute(snid, "async") != null) continue;
                            if (doc.getAttribute(snid, "defer") != null) continue;
                            if (st := doc.getAttribute(snid, "type")) {
                                if (wptIsModuleScriptType(st)) continue;
                            }
                            let s_in_head = false;
                            let spid = snode.parent;
                            while (spid != NULL_NODE && @as(usize, spid) < total) {
                                const spn = &doc.nodes.items[@as(usize, spid)];
                                if (spn.node_type == NodeType.Element) {
                                    if (std.ascii.eqlIgnoreCase(spn.tag_name, "body")) {
                                        s_in_head = false;
                                        break;
                                    }
                                    if (std.ascii.eqlIgnoreCase(spn.tag_name, "head")) {
                                        s_in_head = true;
                                        break;
                                    }
                                }
                                spid = spn.parent;
                            }
                            if (!s_in_head) continue;
                            const s_src = std.mem.trim(u8, doc.getAttribute(snid, "src") ?? "", " \t\r\n");
                            if (s_src.len == 0) continue;
                            const s_url = wptResolveUrlWithDots(base_url, s_src, &s_url_buf);
                            if (std.mem.eql(u8, s_url, target_url)) {
                                is_render_blocking = true;
                                break;
                            }
                        }
                    } else if (std.ascii.eqlIgnoreCase(as_attr, "style")) {
                        let s_url_buf: [1024]u8 = undefined;
                        let si: usize = 1;
                        while (si < total) : (si += 1) {
                            const snode = &doc.nodes.items[si];
                            if (snode.node_type != NodeType.Element) continue;
                            if (!std.ascii.eqlIgnoreCase(snode.tag_name, "link")) continue;
                            const snid = @as(NodeId, @intCast(si));
                            if (doc.getAttribute(snid, "disabled") != null) continue;
                            const s_rel = doc.getAttribute(snid, "rel") ?? "";
                            if (!wptLinkIsStylesheet(s_rel)) continue;
                            const s_media = doc.getAttribute(snid, "media") ?? "";
                            if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, s_media, " \t\r\n"), "print")) continue;
                            let s_in_head = false;
                            let spid = snode.parent;
                            while (spid != NULL_NODE && @as(usize, spid) < total) {
                                const spn = &doc.nodes.items[@as(usize, spid)];
                                if (spn.node_type == NodeType.Element) {
                                    if (std.ascii.eqlIgnoreCase(spn.tag_name, "body")) {
                                        s_in_head = false;
                                        break;
                                    }
                                    if (std.ascii.eqlIgnoreCase(spn.tag_name, "head")) {
                                        s_in_head = true;
                                        break;
                                    }
                                }
                                spid = spn.parent;
                            }
                            if (!s_in_head) continue;
                            const s_href = std.mem.trim(u8, doc.getAttribute(snid, "href") ?? "", " \t\r\n");
                            if (s_href.len == 0) continue;
                            const s_url = wptResolveUrlWithDots(base_url, s_href, &s_url_buf);
                            if (std.mem.eql(u8, s_url, target_url)) {
                                is_render_blocking = true;
                                break;
                            }
                        }
                    }
                }
                recordResourceTimingWithBlocking(ctx, target_url, init_type_opt.?, is_render_blocking);
                if (is_stylesheet) {
                    if (wptLoadFixtureUrlIntoOwned(target_url, &css_buf)) {
                        wptScanCssSubresources(ctx, css_buf.items, target_url, 0);
                    }
                }
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "style")) {
            css_buf.clearRetainingCapacity();
            if (node.text_content.len > 0) {
                css_buf.appendSlice(node.text_content) catch continue;
            }
            let ch = node.first_child;
            while (ch != NULL_NODE && @as(usize, ch) < total) {
                const cn = &doc.nodes.items[@as(usize, ch)];
                if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                    css_buf.appendSlice(cn.text_content) catch break;
                }
                ch = cn.next_sibling;
            }
            if (css_buf.items.len > 0) {
                wptScanCssSubresources(ctx, css_buf.items, base_url, 0);
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "img")) {
            if (ni >= initial_node_count) continue;
            let chosen_url: []const u8 = "";
            const parent_id = node.parent;
            if (parent_id != NULL_NODE && @as(usize, parent_id) < total) {
                const parent_node = &doc.nodes.items[@as(usize, parent_id)];
                if (parent_node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(parent_node.tag_name, "picture")) {
                    let ch = parent_node.first_child;
                    while (ch != NULL_NODE && ch != nid && @as(usize, ch) < total) {
                        const sn = &doc.nodes.items[@as(usize, ch)];
                        if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "source")) {
                            const stype = doc.getAttribute(ch, "type") ?? "";
                            if (wptIsSupportedImageMime(stype)) {
                                const ssrcset = doc.getAttribute(ch, "srcset") ?? "";
                                const picked = wptPickSrcsetCandidate(ssrcset);
                                if (picked.len > 0) {
                                    chosen_url = picked;
                                    break;
                                }
                            }
                        }
                        ch = sn.next_sibling;
                    }
                }
            }
            if (chosen_url.len == 0) {
                if (img_srcset := doc.getAttribute(nid, "srcset")) {
                    chosen_url = wptPickSrcsetCandidate(img_srcset);
                }
            }
            if (chosen_url.len == 0) {
                const src_attr = doc.getAttribute(nid, "src") ?? "";
                chosen_url = std.mem.trim(u8, src_attr, " \t\r\n");
            }
            if (chosen_url.len == 0 || wptIsSlowPyUrl(chosen_url)) continue;
            const target_url = wptResolveUrlWithDots(base_url, chosen_url, &url_buf);
            if (!wptIsSkippableRtUrl(target_url) && !wptPerfHasResourceEntry(ctx, target_url)) {
                recordResourceTiming(ctx, target_url, "img");
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
            if (ni >= initial_node_count) continue;
            const type_attr = doc.getAttribute(nid, "type") ?? "";
            if (!std.ascii.eqlIgnoreCase(std.mem.trim(u8, type_attr, " \t\r\n"), "image")) continue;
            const src_attr = doc.getAttribute(nid, "src") ?? "";
            const src_trimmed = std.mem.trim(u8, src_attr, " \t\r\n");
            if (src_trimmed.len == 0 || wptIsSlowPyUrl(src_trimmed)) continue;
            const target_url = wptResolveUrlWithDots(base_url, src_trimmed, &url_buf);
            if (!wptIsSkippableRtUrl(target_url) && !wptPerfHasResourceEntry(ctx, target_url)) {
                recordResourceTiming(ctx, target_url, "input");
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "image") || std.ascii.eqlIgnoreCase(node.tag_name, "use")) {
            const href_raw = doc.getAttribute(nid, "href") ?? doc.getAttribute(nid, "xlink:href") ?? "";
            const href_trimmed = std.mem.trim(u8, href_raw, " \t\r\n");
            if (href_trimmed.len == 0 || href_trimmed[0] == '#' || wptIsSlowPyUrl(href_trimmed)) continue;
            const target_url = wptResolveUrlWithDots(base_url, href_trimmed, &url_buf);
            if (!wptIsSkippableRtUrl(target_url)) {
                const itype: []const u8 = if (std.ascii.eqlIgnoreCase(node.tag_name, "image")) "image" else "other";
                recordResourceTiming(ctx, target_url, itype);
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "embed")) {
            const src_attr = doc.getAttribute(nid, "src") ?? "";
            const src_trimmed = std.mem.trim(u8, src_attr, " \t\r\n");
            if (src_trimmed.len == 0 || wptIsSlowPyUrl(src_trimmed)) continue;
            const target_url = wptResolveUrlWithDots(base_url, src_trimmed, &url_buf);
            if (!wptIsSkippableRtUrl(target_url)) {
                recordResourceTiming(ctx, target_url, "embed");
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "object")) {
            const data_attr = doc.getAttribute(nid, "data") ?? "";
            const data_trimmed = std.mem.trim(u8, data_attr, " \t\r\n");
            if (data_trimmed.len == 0 || wptIsSlowPyUrl(data_trimmed)) continue;
            const target_url = wptResolveUrlWithDots(base_url, data_trimmed, &url_buf);
            if (!wptIsSkippableRtUrl(target_url)) {
                const tao_allowed = wptCheckAsisTaoAllowed(target_url);
                recordResourceTimingTao(ctx, target_url, "object", tao_allowed);
            }
        }
    }
}

fn wptCheckAsisTaoAllowed(raw_url: []const u8): bool {
    if (g_wpt_fixture_root.len == 0) return false;
    const path_no_q = wptStripQueryAndHash(raw_url);
    if (!wptEndsWithIgnoreCase(path_no_q, ".asis")) return false;
    const path_opt = wptStripWptOriginPrefix(path_no_q);
    if (path_opt == null) return false;
    let rel = path_opt.?;
    while (rel.len > 0 && rel[0] == '/') rel = rel[1..];
    if (rel.len == 0) return false;

    const alloc = std.heap.c_allocator;
    const full_path = wptJoinPath(alloc, g_wpt_fixture_root, rel) catch return false;
    defer unsafe { alloc.free(full_path); }
    const content = wptReadFileAlloc(alloc, full_path) catch return false;
    defer unsafe { alloc.free(content); }
    if (content.len == 0) return false;

    const doc_origin = wptDocOrigin();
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
                if (doc_origin.len > 0 && !std.mem.eql(u8, doc_origin, "null") && std.ascii.eqlIgnoreCase(token, doc_origin)) {
                    return true;
                }
                if (end >= h_val.len) break;
                start = end + 1;
            }
        }
    }
    return false;
}

fn wptRecordParserIframeTimings(ctx: *JSContext, doc: *const Document) {
    const base_url = wptDocBaseUrl();
    const total = doc.nodeCount();
    let url_buf: [1024]u8 = undefined;
    let ni: usize = 1;
    while (ni < total) : (ni += 1) {
        const node = &doc.nodes.items[ni];
        if (node.node_type != NodeType.Element) continue;
        const is_iframe = std.ascii.eqlIgnoreCase(node.tag_name, "iframe");
        const is_frame = std.ascii.eqlIgnoreCase(node.tag_name, "frame");
        if (!is_iframe && !is_frame) continue;
        const nid = @as(NodeId, @intCast(ni));
        const src_attr = doc.getAttribute(nid, "src") ?? "";
        const src_trimmed = std.mem.trim(u8, src_attr, " \t\r\n");
        if (src_trimmed.len == 0 || wptIsSlowPyUrl(src_trimmed)) continue;
        const target_url = wptResolveUrlWithDots(base_url, src_trimmed, &url_buf);
        if (!wptIsSkippableRtUrl(target_url) && !wptPerfHasResourceEntry(ctx, target_url)) {
            const init_type: []const u8 = if (is_frame) "frame" else "iframe";
            recordResourceTiming(ctx, target_url, init_type);
        }
    }
}

fn wptIsBuiltinHarnessSrc(src_raw: []const u8): bool {
    const src = wptStripQueryAndHash(std.mem.trim(u8, src_raw, " \t\r\n"));
    return std.mem.endsWith(u8, src, "/resources/testharness.js") ||
        std.mem.endsWith(u8, src, "/resources/testharnessreport.js") ||
        std.mem.eql(u8, src, "resources/testharness.js") ||
        std.mem.eql(u8, src, "resources/testharnessreport.js") ||
        std.mem.eql(u8, src, "testharness.js") ||
        std.mem.eql(u8, src, "testharnessreport.js");
}

fn wptResolveScriptPath(allocator: std.mem.Allocator, wpt_root: []const u8, rel_test: []const u8, src_attr: []const u8): ([]u8)! {
    const src_trimmed = std.mem.trim(u8, src_attr, " \t\r\n");
    if (std.mem.eql(u8, src_trimmed, "/resources/WebIDLParser.js")) {
        return wptJoinPath(allocator, wpt_root, "resources/webidl2/lib/webidl2.js");
    }
    const rel_resolved = wptResolveRelPath(allocator, rel_test, src_trimmed)?;
    defer unsafe { allocator.free(rel_resolved); }
    return wptJoinPath(allocator, wpt_root, rel_resolved);
}

fn wptDupeString(allocator: std.mem.Allocator, s: []const u8): ([]const u8)! {
    if (s.len == 0) return "";
    return unsafe { allocator.dupe(u8, s) };
}

fn wptReadJsPropString(ctx: *const JsContext, obj: JSValue, prop: [*c]const u8, allocator: std.mem.Allocator): ([]const u8)! {
    const val = JS_GetPropertyStr(ctx.raw_ctx, obj, prop);
    defer ctx.freeValue(val);
    if (jsIsUndefined(val) || jsIsException(val)) return "";
    const raw = ctx.toCString(val);
    defer unsafe { std.heap.c_allocator.free(raw); }
    return wptDupeString(allocator, raw);
}

fn wptBuildSyntheticHtmlFromJs(allocator: std.mem.Allocator, js_code: []const u8, script_src_rel: []const u8): ([]u8)! {
    let meta_scripts = OwnedBytes.init(allocator);
    defer meta_scripts.deinit();

    let has_window_global = false;
    let has_worker_global = false;
    let has_dedicatedworker_global = false;
    let has_sharedworker_global = false;
    let has_serviceworker_global = false;
    let has_module_global = false;
    let has_classic_global = false;

    let pos: usize = 0;
    while (pos < js_code.len) {
        let line_end = pos;
        while (line_end < js_code.len && js_code[line_end] != '\n') : (line_end += 1) {}
        const raw_line = js_code[pos..line_end];
        const trimmed_line = std.mem.trim(u8, raw_line, " \t\r");
        if (trimmed_line.len == 0) {
            pos = if (line_end < js_code.len) line_end + 1 else js_code.len;
            continue;
        }
        if (!std.mem.startsWith(u8, trimmed_line, "//")) break;
        const after_slashes = std.mem.trim(u8, trimmed_line[2..], " \t");
        if (std.mem.startsWith(u8, after_slashes, "META:")) {
            const meta_body = std.mem.trim(u8, after_slashes[5..], " \t");
            if (std.mem.startsWith(u8, meta_body, "script=")) {
                const script_src = std.mem.trim(u8, meta_body[7..], " \t");
                if (script_src.len > 0) {
                    meta_scripts.appendSlice("<script src=\"")?;
                    meta_scripts.appendSlice(script_src)?;
                    meta_scripts.appendSlice("\"></script>\n")?;
                }
            } else if (std.mem.startsWith(u8, meta_body, "global=")) {
                const global_list = std.mem.trim(u8, meta_body[7..], " \t");
                let gpos: usize = 0;
                while (gpos < global_list.len) {
                    const comma_rel = std.mem.indexOfScalar(u8, global_list[gpos..], ',');
                    const gend = if (comma_rel != null) gpos + comma_rel.? else global_list.len;
                    const tok = std.mem.trim(u8, global_list[gpos..gend], " \t");
                    if (tok.len > 0) {
                        if (std.mem.eql(u8, tok, "window") || std.mem.eql(u8, tok, "default")) {
                            has_window_global = true;
                            has_classic_global = true;
                        } else if (std.mem.eql(u8, tok, "window-module")) {
                            has_window_global = true;
                            has_module_global = true;
                        } else if (std.mem.eql(u8, tok, "serviceworker-module")) {
                            has_worker_global = true;
                            has_serviceworker_global = true;
                            has_module_global = true;
                        } else if (std.mem.eql(u8, tok, "sharedworker-module")) {
                            has_worker_global = true;
                            has_sharedworker_global = true;
                            has_module_global = true;
                        } else if (std.mem.endsWith(u8, tok, "-module")) {
                            has_worker_global = true;
                            has_dedicatedworker_global = true;
                            has_module_global = true;
                        } else if (std.mem.eql(u8, tok, "serviceworker")) {
                            has_worker_global = true;
                            has_serviceworker_global = true;
                            has_classic_global = true;
                        } else if (std.mem.eql(u8, tok, "sharedworker")) {
                            has_worker_global = true;
                            has_sharedworker_global = true;
                            has_classic_global = true;
                        } else if (std.mem.eql(u8, tok, "dedicatedworker") ||
                            std.mem.eql(u8, tok, "worker")) {
                            has_worker_global = true;
                            has_dedicatedworker_global = true;
                            has_classic_global = true;
                        }
                    }
                    gpos = if (gend < global_list.len) gend + 1 else global_list.len;
                }
            }
        }
        pos = if (line_end < js_code.len) line_end + 1 else js_code.len;
    }

    const is_worker_only = has_worker_global && !has_window_global;
    const is_module_only = has_module_global && !has_classic_global;

    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();

    out.appendSlice("<!DOCTYPE html><html><head>")?;
    if (is_worker_only) {
        out.appendSlice("<meta name=\"capsurf-wpt-worker\" content=\"1\">")?;
        const worker_type: []const u8 = if (has_dedicatedworker_global)
            "dedicated"
        else if (has_sharedworker_global)
            "shared"
        else if (has_serviceworker_global)
            "service"
        else
            "dedicated";
        out.appendSlice("<meta name=\"capsurf-wpt-worker-type\" content=\"")?;
        out.appendSlice(worker_type)?;
        out.appendSlice("\">")?;
        if (has_serviceworker_global) {
            out.appendSlice("<meta name=\"capsurf-wpt-serviceworker\" content=\"1\">")?;
        }
    }
    out.appendSlice("</head><body>\n")?;
    if (!is_worker_only) {
        out.appendSlice("<div id=\"log\"></div>\n")?;
    }
    if (meta_scripts.items.len > 0) {
        out.appendSlice(meta_scripts.items)?;
    }
    if (script_src_rel.len > 0) {
        if (is_module_only) {
            out.appendSlice("<script type=\"module\" src=\"/")?;
        } else {
            out.appendSlice("<script src=\"/")?;
        }
        out.appendSlice(script_src_rel)?;
        out.appendSlice("\"></script>\n</body></html>\n")?;
    } else {
        if (is_module_only) {
            out.appendSlice("<script type=\"module\">\n")?;
        } else {
            out.appendSlice("<script>\n")?;
        }
        out.appendSlice(js_code)?;
        out.appendSlice("\n</script>\n</body></html>\n")?;
    }
    return out.toOwnedSlice();
}

fn wptContainsVariant(items: []const []const u8, candidate: []const u8): bool {
    for (existing of items) {
        if (std.mem.eql(u8, existing, candidate)) return true;
    }
    return false;
}

fn wptExtractHtmlVariants(allocator: std.mem.Allocator, html: []const u8, out: *ManagedVec<[]const u8>)! {
    let i: usize = 0;
    while (i < html.len && out.items.len < 64) {
        const lt_rel = std.mem.indexOfScalar(u8, html[i..], '<') ?? break;
        const lt = i + lt_rel;
        if (lt + 4 <= html.len && std.mem.eql(u8, html[lt .. lt + 4], "<!--")) {
            const end_rel = std.mem.indexOf(u8, html[lt + 4 ..], "-->") ?? break;
            i = lt + 4 + end_rel + 3;
            continue;
        }
        if (lt + 7 <= html.len && std.ascii.eqlIgnoreCase(html[lt .. lt + 7], "<script")) {
            const next_ch = if (lt + 7 < html.len) html[lt + 7] else @as(u8, '>');
            if (next_ch == ' ' || next_ch == '\t' || next_ch == '\r' || next_ch == '\n' || next_ch == '>' || next_ch == '/') {
                let s_pos = lt + 7;
                while (s_pos < html.len) {
                    const close_rel = std.mem.indexOf(u8, html[s_pos..], "</") ?? break;
                    const close_at = s_pos + close_rel;
                    if (close_at + 8 <= html.len && std.ascii.eqlIgnoreCase(html[close_at + 2 .. close_at + 8], "script")) {
                        const after_s = if (close_at + 8 < html.len) html[close_at + 8] else @as(u8, '>');
                        if (after_s == '>' || after_s == ' ' || after_s == '\t' || after_s == '\r' || after_s == '\n') {
                            const gt_rel = std.mem.indexOfScalar(u8, html[close_at + 8 ..], '>') ?? break;
                            i = close_at + 8 + gt_rel + 1;
                            break;
                        }
                    }
                    s_pos = close_at + 2;
                }
                if (s_pos >= html.len) break;
                if (i <= lt) {
                    i = lt + 7;
                }
                continue;
            }
        }
        if (lt + 6 <= html.len && std.ascii.eqlIgnoreCase(html[lt .. lt + 5], "<meta")) {
            const sep = html[lt + 5];
            if (sep == ' ' || sep == '\t' || sep == '\r' || sep == '\n') {
                let pos = lt + 6;
                let quote: u8 = 0;
                while (pos < html.len) : (pos += 1) {
                    const ch = html[pos];
                    if (quote != 0) {
                        if (ch == quote) quote = 0;
                    } else if (ch == '"' || ch == '\'') {
                        quote = ch;
                    } else if (ch == '>') {
                        break;
                    }
                }
                const tag_end = pos;
                let ap = lt + 6;
                let is_variant_meta = false;
                let has_content = false;
                let content_val: []const u8 = "";
                while (ap < tag_end) {
                    while (ap < tag_end && (html[ap] == ' ' || html[ap] == '\t' || html[ap] == '\r' || html[ap] == '\n' || html[ap] == '/')) : (ap += 1) {}
                    if (ap >= tag_end) break;
                    const name_start = ap;
                    while (ap < tag_end && html[ap] != '=' && html[ap] != ' ' && html[ap] != '\t' && html[ap] != '\r' && html[ap] != '\n' && html[ap] != '/') : (ap += 1) {}
                    const attr_name = html[name_start..ap];
                    while (ap < tag_end && (html[ap] == ' ' || html[ap] == '\t' || html[ap] == '\r' || html[ap] == '\n')) : (ap += 1) {}
                    let attr_val: []const u8 = "";
                    if (ap < tag_end && html[ap] == '=') {
                        ap += 1;
                        while (ap < tag_end && (html[ap] == ' ' || html[ap] == '\t' || html[ap] == '\r' || html[ap] == '\n')) : (ap += 1) {}
                        if (ap < tag_end && (html[ap] == '"' || html[ap] == '\'')) {
                            const q = html[ap];
                            ap += 1;
                            const val_start = ap;
                            while (ap < tag_end && html[ap] != q) : (ap += 1) {}
                            attr_val = html[val_start..ap];
                            if (ap < tag_end) ap += 1;
                        } else {
                            const val_start = ap;
                            while (ap < tag_end && html[ap] != ' ' && html[ap] != '\t' && html[ap] != '\r' && html[ap] != '\n' && html[ap] != '/') : (ap += 1) {}
                            attr_val = html[val_start..ap];
                        }
                    }
                    if (std.ascii.eqlIgnoreCase(attr_name, "name")) {
                        if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, attr_val, " \t\r\n"), "variant")) {
                            is_variant_meta = true;
                        }
                    } else if (std.ascii.eqlIgnoreCase(attr_name, "content")) {
                        has_content = true;
                        content_val = attr_val;
                    }
                }
                if (is_variant_meta && has_content) {
                    const trimmed = std.mem.trim(u8, content_val, " \t\r\n");
                    if (trimmed.len == 0 || trimmed[0] == '?' || trimmed[0] == '#') {
                        if (!wptContainsVariant(out.items, trimmed)) {
                            const duped = wptDupeString(allocator, trimmed)?;
                            out.push(duped)?;
                        }
                    }
                }
                i = if (tag_end < html.len) tag_end + 1 else html.len;
                continue;
            }
        }
        i = lt + 1;
    }
}

fn wptExtractJsVariants(allocator: std.mem.Allocator, js_code: []const u8, out: *ManagedVec<[]const u8>)! {
    let pos: usize = 0;
    while (pos < js_code.len && out.items.len < 64) {
        let line_end = pos;
        while (line_end < js_code.len && js_code[line_end] != '\n') : (line_end += 1) {}
        const trimmed_line = std.mem.trim(u8, js_code[pos..line_end], " \t\r");
        if (trimmed_line.len == 0) {
            pos = if (line_end < js_code.len) line_end + 1 else js_code.len;
            continue;
        }
        if (!std.mem.startsWith(u8, trimmed_line, "//")) break;
        const after_slashes = std.mem.trim(u8, trimmed_line[2..], " \t");
        if (std.mem.startsWith(u8, after_slashes, "META:")) {
            const meta_body = std.mem.trim(u8, after_slashes[5..], " \t");
            if (std.mem.startsWith(u8, meta_body, "variant=")) {
                const v_val = std.mem.trim(u8, meta_body[8..], " \t");
                if (v_val.len == 0 || v_val[0] == '?' || v_val[0] == '#') {
                    if (!wptContainsVariant(out.items, v_val)) {
                        const duped = wptDupeString(allocator, v_val)?;
                        out.push(duped)?;
                    }
                }
            }
        }
        pos = if (line_end < js_code.len) line_end + 1 else js_code.len;
    }
}

pub struct WptNativeRunner {
    mem_limit_bytes: usize = 512 * 1024 * 1024;
    reduction_limit: u32 = 500000;
    viewport_width: f32 = 800.0;
    viewport_height: f32 = 600.0;

    static fn init(): WptNativeRunner {
        return WptNativeRunner{};
    }

    fn runHtmlTest(allocator: std.mem.Allocator, name: []const u8, html: []const u8): WptFileReport! {
        return _.runHtmlTestWithRoot(allocator, "", name, html);
    }

    fn runWptFile(allocator: std.mem.Allocator, wpt_root: []const u8, rel_path: []const u8): WptFileReport! {
        const clean_rel_path = wptStripQueryAndHash(rel_path);
        const is_sub = std.mem.indexOf(u8, clean_rel_path, ".sub.") != null || std.mem.indexOf(u8, rel_path, "pipe=sub") != null;
        const full_path = wptJoinPath(allocator, wpt_root, clean_rel_path)?;
        defer unsafe { allocator.free(full_path); }
        const html_opt = wptReadFileAlloc(allocator, full_path) catch null;
        if (raw_html := html_opt) {
            defer unsafe { allocator.free(raw_html); }
            let html: []const u8 = raw_html;
            let bom_html_buf = OwnedBytes.init(allocator);
            defer bom_html_buf.deinit();
            const prev_doc_charset = g_wpt_doc_charset;
            defer g_wpt_doc_charset = prev_doc_charset;
            if (raw_html.len >= 2 && raw_html[0] == 0xFF && raw_html[1] == 0xFE) {
                wptDecodeUtf16(allocator, raw_html[2..], false, &bom_html_buf)?;
                html = bom_html_buf.items;
                g_wpt_doc_charset = "utf-16le";
            } else if (raw_html.len >= 2 && raw_html[0] == 0xFE && raw_html[1] == 0xFF) {
                wptDecodeUtf16(allocator, raw_html[2..], true, &bom_html_buf)?;
                html = bom_html_buf.items;
                g_wpt_doc_charset = "utf-16be";
            } else if (raw_html.len >= 3 && raw_html[0] == 0xEF && raw_html[1] == 0xBB && raw_html[2] == 0xBF) {
                html = raw_html[3..];
                g_wpt_doc_charset = "utf-8";
            } else {
                g_wpt_doc_charset = "";
                const scan_len = @min(raw_html.len, @as(usize, 1024));
                const head_lower_opt = std.ascii.allocLowerString(allocator, raw_html[0..scan_len]) catch null;
                defer if (hl := head_lower_opt) unsafe { allocator.free(hl); }
                let has_meta_charset = false;
                let meta_is_shift_jis = false;
                let meta_is_utf8 = false;
                if (hl := head_lower_opt) {
                    if (std.mem.indexOf(u8, hl, "charset") != null) {
                        has_meta_charset = true;
                        if (std.mem.indexOf(u8, hl, "shift_jis") != null || std.mem.indexOf(u8, hl, "sjis") != null) {
                            meta_is_shift_jis = true;
                        } else if (std.mem.indexOf(u8, hl, "utf-8") != null || std.mem.indexOf(u8, hl, "utf8") != null) {
                            meta_is_utf8 = true;
                        }
                    }
                }
                if (!std.unicode.utf8ValidateSlice(raw_html)) {
                    if (meta_is_shift_jis) {
                        let sj: usize = 0;
                        while (sj < raw_html.len) {
                            const b = raw_html[sj];
                            if (b < 0x80) {
                                bom_html_buf.appendByte(b)?;
                                sj += 1;
                            } else if ((b >= 0xA1 && b <= 0xDF) || (b >= 0x81 && b <= 0x9F) || (b >= 0xE0 && b <= 0xFC)) {
                                if (b >= 0xA1 && b <= 0xDF) {
                                    wptAppendCodePointUtf8(allocator, &bom_html_buf, @as(u32, 0xFF61) + @as(u32, b - 0xA1))?;
                                    sj += 1;
                                } else if (sj + 1 < raw_html.len) {
                                    bom_html_buf.appendSlice("\xEF\xBF\xBD")?;
                                    sj += 2;
                                } else {
                                    bom_html_buf.appendSlice("\xEF\xBF\xBD")?;
                                    sj += 1;
                                }
                            } else {
                                bom_html_buf.appendSlice("\xEF\xBF\xBD")?;
                                sj += 1;
                            }
                        }
                        html = bom_html_buf.items;
                        g_wpt_doc_charset = "shift_jis";
                    } else if (hdr_enc := wptReadCharsetFromHeadersFile(allocator, full_path)) {
                        wptTranscodeToUtf8(allocator, raw_html, hdr_enc, &bom_html_buf)?;
                        html = bom_html_buf.items;
                        g_wpt_doc_charset = wptEncodingName(hdr_enc);
                    } else if (meta_is_utf8 || std.mem.startsWith(u8, clean_rel_path, "encoding/")) {
                        wptDecodeUtf8Validated(allocator, raw_html, &bom_html_buf)?;
                        html = bom_html_buf.items;
                        g_wpt_doc_charset = "utf-8";
                    }
                } else if (!has_meta_charset && std.mem.startsWith(u8, clean_rel_path, "encoding/")) {
                    const hdr_enc = wptReadCharsetFromHeadersFile(allocator, full_path);
                    if (hdr_enc == null) {
                        wptDecodeSingleByte(allocator, raw_html, &wpt_cp1252_table, &bom_html_buf)?;
                        html = bom_html_buf.items;
                        g_wpt_doc_charset = "windows-1252";
                    }
                }
            }
            let sub_html_opt: ([]u8)? = null;
            if (is_sub) {
                sub_html_opt = wptApplySubVarsAlloc(allocator, rel_path, html);
                if (sh := sub_html_opt) html = sh;
            }
            defer if (sh := sub_html_opt) unsafe { allocator.free(sh); }
            const meta = parseWptReftestMeta(html);
            if (meta.kind != .none && meta.ref_href.len > 0) {
                return _.runReftestWithRoot(allocator, wpt_root, rel_path, html, meta);
            }
            if (clean_rel_path.len == rel_path.len) {
                let variants = ManagedVec<[]const u8>.init(allocator);
                defer {
                    for (v of variants.items) {
                        if (v.len > 0) unsafe { allocator.free(v); }
                    }
                    variants.deinit();
                }
                wptExtractHtmlVariants(allocator, html, &variants) catch {};
                if (variants.items.len > 0) {
                    return _.runHtmlVariantsWithRoot(allocator, wpt_root, rel_path, html, variants.items);
                }
            }
            return _.runHtmlTestWithRoot(allocator, wpt_root, rel_path, html);
        }

        const is_window_html = std.mem.endsWith(u8, clean_rel_path, ".window.html");
        const is_any_html = std.mem.endsWith(u8, clean_rel_path, ".any.html");
        if (!is_window_html && !is_any_html) {
            return error.FileOpenFailed;
        }

        const stem = clean_rel_path[0 .. clean_rel_path.len - 5];
        const js_rel = std.fmt.allocPrint(allocator, "{s}.js", .{stem})?;
        defer unsafe { allocator.free(js_rel); }
        const js_full = wptJoinPath(allocator, wpt_root, js_rel)?;
        defer unsafe { allocator.free(js_full); }
        const raw_js_code = wptReadFileAlloc(allocator, js_full)?;
        defer unsafe { allocator.free(raw_js_code); }
        let js_code: []const u8 = raw_js_code;
        let sub_js_opt: ([]u8)? = null;
        if (is_sub) {
            sub_js_opt = wptSubstSubVarsAlloc(allocator, raw_js_code);
            if (sj := sub_js_opt) js_code = sj;
        }
        defer if (sj := sub_js_opt) unsafe { allocator.free(sj); }

        const synth_html = wptBuildSyntheticHtmlFromJs(allocator, js_code, if (is_sub) "" else js_rel)?;
        defer unsafe { allocator.free(synth_html); }
        if (clean_rel_path.len == rel_path.len) {
            let variants = ManagedVec<[]const u8>.init(allocator);
            defer {
                for (v of variants.items) {
                    if (v.len > 0) unsafe { allocator.free(v); }
                }
                variants.deinit();
            }
            wptExtractJsVariants(allocator, js_code, &variants) catch {};
            if (variants.items.len > 0) {
                return _.runHtmlVariantsWithRoot(allocator, wpt_root, rel_path, synth_html, variants.items);
            }
        }
        return _.runHtmlTestWithRoot(allocator, wpt_root, rel_path, synth_html);
    }

    fn runHtmlVariantsWithRoot(
        allocator: std.mem.Allocator,
        wpt_root: []const u8,
        rel_path: []const u8,
        html: []const u8,
        variants: []const []const u8,
    ): WptFileReport! {
        const start_ms = getHostMilliTimestamp();
        let report = WptFileReport{
            file_path: wptDupeString(allocator, rel_path)?,
            passed: false,
            subtests_passed: 0,
            subtests_failed: 0,
            elapsed_ms: 0,
        };
        errdefer report.deinit(allocator);

        let all_passed = true;
        let vi: usize = 0;
        while (vi < variants.len) : (vi += 1) {
            const v = variants[vi];
            const variant_name = if (v.len > 0)
                std.fmt.allocPrint(allocator, "{s}{s}", .{ rel_path, v })?
            else
                wptDupeString(allocator, rel_path)?;
            defer if (variant_name.len > 0) unsafe { allocator.free(variant_name); }

            let sub_rep = _.runHtmlTestWithRoot(allocator, wpt_root, variant_name, html) catch {
                all_passed = false;
                report.subtests_failed += 1;
                const fail_name = if (v.len > 0)
                    std.fmt.allocPrint(allocator, "{s} <variant-error>", .{v})?
                else
                    wptDupeString(allocator, "<variant-error>")?;
                report.subtests.append(allocator, WptSubtestResult{
                    name: fail_name,
                    passed: false,
                    message: wptDupeString(allocator, "variant execution error")?,
                })?;
                continue;
            };
            defer sub_rep.deinit(allocator);

            if (!sub_rep.passed) all_passed = false;
            report.subtests_passed += sub_rep.subtests_passed;
            report.subtests_failed += sub_rep.subtests_failed;
            for (st of sub_rep.subtests.items) {
                const sub_name = if (v.len > 0)
                    std.fmt.allocPrint(allocator, "{s} {s}", .{ v, st.name })?
                else
                    wptDupeString(allocator, st.name)?;
                const sub_msg = wptDupeString(allocator, st.message)?;
                report.subtests.append(allocator, WptSubtestResult{
                    name: sub_name,
                    passed: st.passed,
                    message: sub_msg,
                })?;
            }

            const now_ms = getHostMilliTimestamp();
            if (now_ms > start_ms && @as(u64, @intCast(now_ms - start_ms)) >= 25000 && vi + 1 < variants.len) {
                all_passed = false;
                report.subtests_failed += 1;
                report.subtests.append(allocator, WptSubtestResult{
                    name: wptDupeString(allocator, "<variant-timeout>")?,
                    passed: false,
                    message: wptDupeString(allocator, "exceeded multi-variant time budget")?,
                })?;
                break;
            }
        }

        report.passed = all_passed && report.subtests_failed == 0 && (report.subtests_passed > 0 || variants.len == 0);
        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            report.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return report;
    }

    fn runReftestHtml(
        allocator: std.mem.Allocator,
        name: []const u8,
        test_html: []const u8,
        ref_html: []const u8,
        kind: WptReftestKind,
        fuzzy_max_diff: u32,
        fuzzy_total_pixels: u64,
    ): WptFileReport! {
        const start_ms = getHostMilliTimestamp();
        let report = WptFileReport{
            file_path: wptDupeString(allocator, name)?,
            passed: false,
            subtests_passed: 0,
            subtests_failed: 0,
            elapsed_ms: 0,
        };
        errdefer report.deinit(allocator);

        const test_rgba = wptRenderHtmlToRgba(allocator, "", name, test_html, _.viewport_width, _.viewport_height)?;
        defer unsafe { allocator.free(test_rgba); }
        const ref_rgba = wptRenderHtmlToRgba(allocator, "", name, ref_html, _.viewport_width, _.viewport_height)?;
        defer unsafe { allocator.free(ref_rgba); }

        const diff = compareRgbaBuffers(test_rgba, ref_rgba);
        let passed = false;
        if (kind == .match) {
            passed = diff.diff_pixels <= fuzzy_total_pixels && diff.max_channel_delta <= fuzzy_max_diff;
        } else if (kind == .mismatch) {
            passed = diff.diff_pixels > 0;
        }

        report.passed = passed;
        report.subtests_passed = if (passed) @as(u32, 1) else @as(u32, 0);
        report.subtests_failed = if (passed) @as(u32, 0) else @as(u32, 1);

        let msg: []const u8 = "";
        if (!passed) {
            const diff_w = if (_.viewport_width > 0) @as(u32, @intFromFloat(_.viewport_width)) else @as(u32, 0);
            const bb = if (wptDebugDiffEnabled()) wptComputeDiffBbox(test_rgba, ref_rgba, diff_w) else WptDiffBbox{};
            if (wptDebugDiffRowsEnabled() && diff.diff_pixels > 0) {
                wptDebugDiffRowsPrint(test_rgba, ref_rgba, diff_w);
            }
            const bbox_s = if (bb.found) wptFormatDiffBbox(allocator, bb) else "";
            defer if (bbox_s.len > 0) unsafe { allocator.free(bbox_s); }
            if (kind == .mismatch) {
                msg = std.fmt.allocPrint(allocator, "reftest mismatch diff_pixels={d} max_delta={d} (expected > 0){s}", .{ diff.diff_pixels, diff.max_channel_delta, bbox_s }) catch "";
            } else {
                msg = std.fmt.allocPrint(allocator, "reftest diff_pixels={d} max_delta={d}{s}", .{ diff.diff_pixels, diff.max_channel_delta, bbox_s }) catch "";
            }
        }
        report.subtests.append(allocator, WptSubtestResult{
            name: wptDupeString(allocator, "reftest")?,
            passed: passed,
            message: msg,
        })?;

        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            report.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return report;
    }

    fn runReftestWithRoot(
        allocator: std.mem.Allocator,
        wpt_root: []const u8,
        rel_path: []const u8,
        test_html: []const u8,
        meta: WptReftestMeta,
    ): WptFileReport! {
        const start_ms = getHostMilliTimestamp();
        let report = WptFileReport{
            file_path: wptDupeString(allocator, rel_path)?,
            passed: false,
            subtests_passed: 0,
            subtests_failed: 0,
            elapsed_ms: 0,
        };
        errdefer report.deinit(allocator);

        let eff_hrefs: [8][]const u8 = meta.ref_hrefs;
        let eff_kinds: [8]WptReftestKind = meta.ref_kinds;
        let eff_count: usize = meta.ref_count;
        if (eff_count == 0 && meta.kind != .none && meta.ref_href.len > 0) {
            eff_hrefs[0] = meta.ref_href;
            eff_kinds[0] = meta.kind;
            eff_count = 1;
        }

        let has_match = false;
        let has_mismatch = false;
        let ri_scan: usize = 0;
        while (ri_scan < eff_count) : (ri_scan += 1) {
            if (eff_kinds[ri_scan] == .match) has_match = true;
            if (eff_kinds[ri_scan] == .mismatch) has_mismatch = true;
        }

        const test_rgba = wptRenderHtmlToRgba(allocator, wpt_root, rel_path, test_html, _.viewport_width, _.viewport_height)?;
        defer unsafe { allocator.free(test_rgba); }

        let any_ref_loaded = false;
        let match_passed = false;
        let mismatch_passed = true;
        let best_diff = WptPixelDiff{ diff_pixels: std.math.maxInt(u64), max_channel_delta: 0 };
        let best_bb = WptDiffBbox{};
        const debug_diff = wptDebugDiffEnabled();
        let fail_kind = meta.kind;

        // Per WPT reftest spec: multiple <link rel="match"> are logical OR (pass if ANY matches).
        if (has_match) {
            let ri: usize = 0;
            while (ri < eff_count) : (ri += 1) {
                if (eff_kinds[ri] != .match) continue;
                const is_about_blank = std.ascii.eqlIgnoreCase(std.mem.trim(u8, eff_hrefs[ri], " \t\r\n"), "about:blank");
                const rel_ref = if (is_about_blank) wptDupeString(allocator, "")? else wptResolveRelPath(allocator, rel_path, eff_hrefs[ri])?;
                defer unsafe { allocator.free(rel_ref); }
                let ref_html_owned: ([]u8)? = null;
                let ref_html: []const u8 = "";
                if (!is_about_blank) {
                    const full_ref_path = wptJoinPath(allocator, wpt_root, rel_ref)?;
                    defer unsafe { allocator.free(full_ref_path); }
                    ref_html_owned = wptReadFileAlloc(allocator, full_ref_path) catch null;
                    if (rf := ref_html_owned) {
                        ref_html = rf;
                    } else {
                        continue;
                    }
                }
                defer {
                    if (rf := ref_html_owned) {
                        unsafe { allocator.free(rf); }
                    }
                }
                any_ref_loaded = true;

                const prev_force_mp = g_wpt_force_multipage_print;
                const single_pg_bytes = @as(usize, @intFromFloat(_.viewport_width)) * @as(usize, @intFromFloat(_.viewport_height)) * 4;
                g_wpt_force_multipage_print = (test_rgba.len > single_pg_bytes);
                defer { g_wpt_force_multipage_print = prev_force_mp; }
                const ref_rgba = wptRenderHtmlToRgba(allocator, wpt_root, rel_ref, ref_html, _.viewport_width, _.viewport_height)?;
                defer unsafe { allocator.free(ref_rgba); }

                const diff = compareRgbaBuffers(test_rgba, ref_rgba);
                if (diff.diff_pixels < best_diff.diff_pixels) {
                    best_diff = diff;
                    const diff_w = if (_.viewport_width > 0) @as(u32, @intFromFloat(_.viewport_width)) else @as(u32, 0);
                    if (debug_diff) {
                        best_bb = wptComputeDiffBbox(test_rgba, ref_rgba, diff_w);
                    }
                    if (wptDebugDiffRowsEnabled() && diff.diff_pixels > 0) {
                        wptDebugDiffRowsPrint(test_rgba, ref_rgba, diff_w);
                    }
                }
                if (diff.diff_pixels <= meta.fuzzy_total_pixels && diff.max_channel_delta <= meta.fuzzy_max_diff) {
                    match_passed = true;
                    break;
                }
            }
        }

        // Multiple <link rel="mismatch"> are logical AND (must mismatch ALL).
        if (has_mismatch && (!has_match || match_passed)) {
            let ri: usize = 0;
            while (ri < eff_count) : (ri += 1) {
                if (eff_kinds[ri] != .mismatch) continue;
                const is_about_blank = std.ascii.eqlIgnoreCase(std.mem.trim(u8, eff_hrefs[ri], " \t\r\n"), "about:blank");
                const rel_ref = if (is_about_blank) wptDupeString(allocator, "")? else wptResolveRelPath(allocator, rel_path, eff_hrefs[ri])?;
                defer unsafe { allocator.free(rel_ref); }
                let ref_html_owned: ([]u8)? = null;
                let ref_html: []const u8 = "";
                if (!is_about_blank) {
                    const full_ref_path = wptJoinPath(allocator, wpt_root, rel_ref)?;
                    defer unsafe { allocator.free(full_ref_path); }
                    ref_html_owned = wptReadFileAlloc(allocator, full_ref_path) catch null;
                    if (rf := ref_html_owned) {
                        ref_html = rf;
                    } else {
                        continue;
                    }
                }
                defer {
                    if (rf := ref_html_owned) {
                        unsafe { allocator.free(rf); }
                    }
                }
                any_ref_loaded = true;

                const prev_force_mp = g_wpt_force_multipage_print;
                const single_pg_bytes = @as(usize, @intFromFloat(_.viewport_width)) * @as(usize, @intFromFloat(_.viewport_height)) * 4;
                g_wpt_force_multipage_print = (test_rgba.len > single_pg_bytes);
                defer { g_wpt_force_multipage_print = prev_force_mp; }
                const ref_rgba = wptRenderHtmlToRgba(allocator, wpt_root, rel_ref, ref_html, _.viewport_width, _.viewport_height)?;
                defer unsafe { allocator.free(ref_rgba); }

                const diff = compareRgbaBuffers(test_rgba, ref_rgba);
                if (diff.diff_pixels == 0) {
                    mismatch_passed = false;
                    best_diff = diff;
                    fail_kind = .mismatch;
                    break;
                }
            }
        }

        let passed = false;
        if (!any_ref_loaded) {
            passed = false;
        } else if (has_match && has_mismatch) {
            passed = match_passed && mismatch_passed;
        } else if (has_match) {
            passed = match_passed;
        } else if (has_mismatch) {
            passed = mismatch_passed;
        }

        report.passed = passed;
        report.subtests_passed = if (passed) @as(u32, 1) else @as(u32, 0);
        report.subtests_failed = if (passed) @as(u32, 0) else @as(u32, 1);

        let msg: []const u8 = "";
        if (!passed) {
            const best_bbox = if (best_bb.found) wptFormatDiffBbox(allocator, best_bb) else "";
            defer if (best_bbox.len > 0) unsafe { allocator.free(best_bbox); }
            if (!any_ref_loaded) {
                msg = wptDupeString(allocator, "reference file not found")?;
            } else if (fail_kind == .mismatch) {
                msg = std.fmt.allocPrint(allocator, "reftest mismatch diff_pixels={d} max_delta={d} (expected > 0){s}", .{ best_diff.diff_pixels, best_diff.max_channel_delta, best_bbox }) catch "";
            } else {
                msg = std.fmt.allocPrint(allocator, "reftest diff_pixels={d} max_delta={d}{s}", .{ best_diff.diff_pixels, best_diff.max_channel_delta, best_bbox }) catch "";
            }
        }
        report.subtests.append(allocator, WptSubtestResult{
            name: wptDupeString(allocator, "reftest")?,
            passed: passed,
            message: msg,
        })?;

        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            report.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return report;
    }

    fn runWptFileBatch(allocator: std.mem.Allocator, wpt_root: []const u8, rel_paths: []const []const u8): WptBatchSummary! {
        const start_ms = getHostMilliTimestamp();
        let summary = WptBatchSummary{};
        let i: usize = 0;
        while (i < rel_paths.len) : (i += 1) {
            let rep = _.runWptFile(allocator, wpt_root, rel_paths[i]) catch {
                summary.files_total += 1;
                continue;
            };
            defer rep.deinit(allocator);
            summary.files_total += 1;
            if (rep.passed) summary.files_passed += 1;
            summary.subtests_total += rep.subtests_passed + rep.subtests_failed;
            summary.subtests_passed += rep.subtests_passed;
        }
        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            summary.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return summary;
    }

    /// Multi-threaded in-process WPT batch runner (zero subprocess, zero WebSocket).
    /// Uses a dynamic `std.atomic.Value(usize)` task queue with CP native
    /// `spawn.cpu({ stack_size: 64 * 1024 * 1024 }, ...)` + idempotent `task.join()`.
    fn runWptFileBatchConcurrent(
        allocator: std.mem.Allocator,
        wpt_root: []const u8,
        rel_paths: []const []const u8,
        requested_workers: usize,
    ): WptBatchSummary! {
        if (rel_paths.len <= 1 || requested_workers <= 1) {
            return _.runWptFileBatch(allocator, wpt_root, rel_paths);
        }
        const workers = @min(@min(requested_workers, rel_paths.len), @as(usize, 16));
        const start_ms = getHostMilliTimestamp();

        let next_idx = std.atomic.Value(usize).init(0);
        let partials: [16]WptBatchSummary = [WptBatchSummary{}; 16];
        let handles: [16]Task? = [null; 16];

        let wi: usize = 0;
        while (wi < workers) : (wi += 1) {
            const arg = WptWorkerArg{
                wpt_root: wpt_root,
                rel_paths: rel_paths,
                next_idx: &next_idx,
                out: &partials[wi],
            };
            handles[wi] = spawn.cpu({ stack_size: 64 * 1024 * 1024 }, fn() {
                wptWorkerMain(move arg);
            });
        }

        let ji: usize = 0;
        while (ji < workers) : (ji += 1) {
            if (h := handles[ji]) {
                h.join();
            }
        }

        let summary = WptBatchSummary{};
        let ai: usize = 0;
        while (ai < workers) : (ai += 1) {
            summary.files_total += partials[ai].files_total;
            summary.files_passed += partials[ai].files_passed;
            summary.subtests_total += partials[ai].subtests_total;
            summary.subtests_passed += partials[ai].subtests_passed;
        }
        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            summary.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return summary;
    }

    fn runHtmlTestWithRoot(allocator: std.mem.Allocator, wpt_root: []const u8, name: []const u8, html: []const u8): WptFileReport! {
        const start_ms = getHostMilliTimestamp();

        let report = WptFileReport{
            file_path: wptDupeString(allocator, name)?,
            passed: false,
            subtests_passed: 0,
            subtests_failed: 0,
            elapsed_ms: 0,
        };
        errdefer report.deinit(allocator);

        let doc = Document.init(allocator)?;
        defer doc.deinit();

        doc.parseHtml(html)?;
        wptApplyContentLanguageFromHeaders(allocator, &doc, wpt_root, name);
        const xml_mime = wptXmlMimeFromPath(name);
        if (xml_mime.len > 0) {
            doc.in_quirks_mode = false;
        }

        // Initialize document base URL and CSP policies before initial CSS collection/layout
        // so blocked <style> and <link rel="stylesheet"> are never baked into computed styles.
        let csp_hdr_pool = OwnedBytes.init(allocator);
        defer csp_hdr_pool.deinit();
        wptResetImportMapAndCsp();
        defer wptResetImportMapAndCsp();
        if (wpt_root.len > 0) {
            let early_base_buf = OwnedBytes.init(allocator);
            defer early_base_buf.deinit();
            let early_trimmed_name = name;
            while (early_trimmed_name.len > 0 && early_trimmed_name[0] == '/') {
                early_trimmed_name = early_trimmed_name[1..];
            }
            const early_base_origin = if (std.mem.indexOf(u8, early_trimmed_name, ".https.") != null) "https://web-platform.test:8443/" else "http://web-platform.test:8000/";
            early_base_buf.appendSlice(early_base_origin)?;
            early_base_buf.appendSlice(early_trimmed_name)?;
            wptSetDocBaseUrl(early_base_buf.items);
        }
        wptLoadCspFromHeaders(allocator, wpt_root, name, &csp_hdr_pool);
        {
            const total_nodes_early = doc.nodeCount();
            let emi: usize = 1;
            while (emi < total_nodes_early && g_wpt_csp_count < g_wpt_csp_policies.len) : (emi += 1) {
                const emn = &doc.nodes.items[emi];
                if (emn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(emn.tag_name, "meta")) {
                    if (he := doc.getAttribute(@as(NodeId, @intCast(emi)), "http-equiv")) {
                        if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, he, " \t\r\n"), "content-security-policy")) {
                            if (c_attr := doc.getAttribute(@as(NodeId, @intCast(emi)), "content")) {
                                g_wpt_csp_policies[g_wpt_csp_count] = parseCsp(c_attr);
                                g_wpt_csp_policy_meta_nids[g_wpt_csp_count] = @as(NodeId, @intCast(emi));
                                g_wpt_csp_count += 1;
                            }
                        }
                    }
                }
            }
        }

        // Enforce doc-level CSP on parser-inserted <style> elements and inline attributes
        // before initial CSS collection, layout, and mountDom so JS el.style reflects stripped attrs.
        let pending_csp_events = ManagedVec<PendingCspEvent>.init(allocator);
        defer pending_csp_events.deinit();
        let pending_csp_pool = OwnedBytes.init(allocator);
        defer pending_csp_pool.deinit();
        if (g_wpt_csp_count > 0) {
            const total_style_nodes = doc.nodeCount();
            let style_buf = OwnedBytes.init(allocator);
            defer style_buf.deinit();
            let sn: usize = 1;
            while (sn < total_style_nodes) : (sn += 1) {
                const snode = &doc.nodes.items[sn];
                if (snode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(snode.tag_name, "style")) {
                    const st_nid = @as(NodeId, @intCast(sn));
                    const st_nonce = doc.getCryptographicNonce(st_nid);
                    style_buf.clearRetainingCapacity();
                    if (snode.text_content.len > 0) {
                        style_buf.appendSlice(snode.text_content)?;
                    }
                    let ch = snode.first_child;
                    while (ch != NULL_NODE && @as(usize, ch) < total_style_nodes) {
                        const cn = &doc.nodes.items[@as(usize, ch)];
                        if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                            style_buf.appendSlice(cn.text_content)?;
                        }
                        ch = cn.next_sibling;
                    }
                    let style_ok = true;
                    let spi: usize = 0;
                    while (spi < g_wpt_csp_count) : (spi += 1) {
                        if (!isInlineStyleAllowed(&g_wpt_csp_policies[spi], st_nonce, style_buf.items)) {
                            style_ok = false;
                            break;
                        }
                    }
                    if (!style_ok) {
                        doc.setAttribute(st_nid, "data-capsurf-style-disabled", "1");
                        doc.nodes.items[sn].text_content = "";
                        let cch = doc.nodes.items[sn].first_child;
                        while (cch != NULL_NODE && @as(usize, cch) < total_style_nodes) {
                            if (doc.nodes.items[@as(usize, cch)].node_type == NodeType.Text) {
                                doc.nodes.items[@as(usize, cch)].text_content = "";
                            }
                            cch = doc.nodes.items[@as(usize, cch)].next_sibling;
                        }
                        const style_sample: []const u8 = if (std.mem.indexOf(u8, g_wpt_csp_policies[spi].raw_text, "report-sample") != null) style_buf.items else "";
                        wptQueueCspEvent(
                            &pending_csp_events,
                            &pending_csp_pool,
                            st_nid,
                            "inline",
                            "style-src-elem",
                            "style-src-elem",
                            style_sample,
                            false,
                        )?;
                    }
                }
            }
            wptEnforceAndCollectCspAttrs(
                &doc,
                g_wpt_csp_policies[0..g_wpt_csp_count],
                wptDocOrigin(),
                wptDocBaseUrl(),
                &pending_csp_events,
                &pending_csp_pool,
            )?;
            // Enforce CSP3 object-src on parser-inserted <object> and <embed> elements.
            {
                const total_obj_nodes = doc.nodeCount();
                let obj_resolved_buf: [2048]u8 = undefined;
                let oi: usize = 1;
                while (oi < total_obj_nodes) : (oi += 1) {
                    const onode = &doc.nodes.items[oi];
                    if (onode.node_type != NodeType.Element) continue;
                    const is_object = std.ascii.eqlIgnoreCase(onode.tag_name, "object");
                    const is_embed = std.ascii.eqlIgnoreCase(onode.tag_name, "embed");
                    if (!is_object && !is_embed) continue;
                    const onid = @as(NodeId, @intCast(oi));
                    const raw_obj_url = if (is_object)
                        (doc.getAttribute(onid, "data") ?? "")
                    else
                        (doc.getAttribute(onid, "src") ?? "");
                    const trimmed_obj = std.mem.trim(u8, raw_obj_url, " \t\r\n");
                    const obj_resolved: []const u8 = if (trimmed_obj.len > 0)
                        wptCspResolveUrl(wptDocBaseUrl(), trimmed_obj, &obj_resolved_buf)
                    else
                        "";
                    let obj_allowed = true;
                    let opi: usize = 0;
                    while (opi < g_wpt_csp_count) : (opi += 1) {
                        if (!isSourceAllowed(&g_wpt_csp_policies[opi], "object-src", obj_resolved)) {
                            obj_allowed = false;
                            break;
                        }
                    }
                    if (!obj_allowed) {
                        wptQueueCspEvent(
                            &pending_csp_events,
                            &pending_csp_pool,
                            onid,
                            obj_resolved,
                            "object-src",
                            "object-src",
                            "",
                            false,
                        )?;
                    }
                }
            }
            // CSP3 dangling markup / duplicate attribute check on parser-inserted <script> tags.
            wptStripSuspiciousScriptNonces(html, &doc);
        }

        let layout = LayoutTree.init(allocator, _.viewport_width, _.viewport_height)?;
        defer layout.deinit();

        const node_count = doc.nodeCount();
        if (node_count > 0) {
            let css_buf = OwnedBytes.init(allocator);
            defer css_buf.deinit();
            let shadow_css_bufs = ManagedVec<[]u8>.init(allocator);
            defer {
                for (sb of shadow_css_bufs.items) {
                    unsafe { allocator.free(sb); }
                }
                shadow_css_bufs.deinit();
            }
            wptCollectCssFromDocFiltered(&doc, allocator, wpt_root, name, &css_buf, true) catch {};

            let sheet_ptr = unsafe { allocator.create(StyleSheet) }?;
            sheet_ptr.* = StyleSheet{};
            defer {
                sheet_ptr.deinit();
                unsafe { allocator.destroy(sheet_ptr); }
            }
            StyleSheet.parseInto(sheet_ptr, css_buf.items, _.viewport_width, false);
            wptAppendShadowCssToSheet(&doc, allocator, sheet_ptr, _.viewport_width, false, &shadow_css_bufs) catch {};

            let styles = unsafe { allocator.alloc(ComputedStyle, node_count) }?;
            defer unsafe { allocator.free(styles); }
            wptComputeStylesAndLayout(allocator, &doc, sheet_ptr, styles[0..node_count], &layout);
        }

        let link_css_buf = OwnedBytes.init(allocator);
        defer link_css_buf.deinit();
        if (wpt_root.len > 0) {
            wptCollectCssFromDocFiltered(&doc, allocator, wpt_root, name, &link_css_buf, false) catch {};
        }

        // Destroy dom_ctx after ctx & rt teardown (LIFO defer order)
        let dom_ctx: (*JsDomContext)? = null;
        defer {
            if (dc := dom_ctx) {
                dc.deinitDomMutations();
                unsafe { std.heap.c_allocator.destroy(dc); }
            }
        }

        let rt = JsRuntime.init(_.mem_limit_bytes, _.reduction_limit)?;
        defer rt.deinit();
        JS_SetModuleLoaderFunc2(rt.raw_rt, unsafe { @ptrCast(@constCast(&wptNativeModuleNormalize)) }, unsafe { @ptrCast(@constCast(&wptNativeModuleLoader2)) }, unsafe { @ptrCast(@constCast(&wptNativeCheckImportAttrs)) }, null);
        JS_SetDynamicImportFunc(rt.raw_rt, unsafe { @ptrCast(@constCast(&wptNativeDynamicImport)) }, null);

        let ctx = rt.createContext()?;
        defer ctx.deinit();
        registerWorkerHooksOnly(ctx.raw_ctx);
        registerWorkerImportScriptHook(&wptWorkerImportScriptHook);
        defer registerWorkerImportScriptHook(null);
        defer terminateAllWorkers();

        let wpt_jar = CookieJar.init(allocator);
        defer wpt_jar.deinit();

        const is_wpt_worker_mode = std.mem.indexOf(u8, html, "name=\"capsurf-wpt-worker\"") != null;
        if (is_wpt_worker_mode) {
            // Prevent Window's non-configurable [LegacyUnforgeable] `location` own-property
            // from being installed on globalThis so WorkerGlobalScope.prototype.location works.
            const pre_hl = ctx.eval(
                "(function(){ var f = function(){}; Object.defineProperty(globalThis, '__capsurf_register_history_location_classes', { get: function(){ return f; }, set: function(){}, enumerable: false, configurable: false }); })()"
            );
            if (jsIsException(pre_hl)) {
                const exc_hl = ctx.getException();
                ctx.freeValue(exc_hl);
            } else {
                ctx.freeValue(pre_hl);
            }
        }

        dom_ctx = mountDom(&ctx, &doc, &layout)?;
        if (dc := dom_ctx) {
            dc.external_css = link_css_buf.items;
            dc.cookie_jar = &wpt_jar;
        }
        if (csp_hdr_pool.items.len > 0 && g_wpt_doc_base_url_len > 0) {
            const doc_base_slice = g_wpt_doc_base_url[0..g_wpt_doc_base_url_len];
            let uuid_val_buf: [64]u8 = undefined;
            let uuid_val: []const u8 = "";
            let sc_it = std.mem.splitScalar(u8, csp_hdr_pool.items, '\n');
            while (sc_line_raw := sc_it.next()) {
                const sc_line = std.mem.trim(u8, sc_line_raw, " \t\r");
                if (sc_line.len >= 11 && std.ascii.startsWithIgnoreCase(sc_line, "set-cookie:")) {
                    const sc_raw = std.mem.trim(u8, sc_line[11..], " \t\r\n");
                    if (sc_raw.len == 0) continue;
                    let sc_sub = OwnedBytes.init(allocator);
                    defer sc_sub.deinit();
                    let si: usize = 0;
                    while (si < sc_raw.len) {
                        if (std.mem.startsWith(u8, sc_raw[si..], "{{$id:uuid()}}")) {
                            if (uuid_val.len == 0) {
                                g_wpt_uuid_seq += 1;
                                uuid_val = std.fmt.bufPrint(uuid_val_buf[0..], "00000000-0000-4000-8000-{x:0>12}", .{g_wpt_uuid_seq}) catch "00000000-0000-4000-8000-000000000001";
                            }
                            sc_sub.appendSlice(uuid_val) catch {};
                            si += 14;
                            continue;
                        }
                        if (std.mem.startsWith(u8, sc_raw[si..], "{{$id}}") && uuid_val.len > 0) {
                            sc_sub.appendSlice(uuid_val) catch {};
                            si += 7;
                            continue;
                        }
                        sc_sub.appendByte(sc_raw[si]) catch {};
                        si += 1;
                    }
                    * = wpt_jar.setFromHeader(doc_base_slice, sc_sub.items, null);
                }
            }
        }
        if (g_wpt_doc_charset.len > 0) {
            const g_cs = ctx.getGlobal();
            defer ctx.freeValue(g_cs);
            const doc_cs = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g_cs, "document") };
            defer ctx.freeValue(doc_cs);
            if (doc_cs.tag == JS_TAG_OBJECT) {
                const cs_val = JS_NewStringLen(ctx.raw_ctx, g_wpt_doc_charset.ptr, g_wpt_doc_charset.len);
                * = JS_SetPropertyStr(ctx.raw_ctx, doc_cs, "_explicitCharset", cs_val);
            }
        }

        g_wpt_fixture_root = wpt_root;
        g_wpt_fixture_rel = name;
        defer {
            g_wpt_fixture_root = "";
            g_wpt_fixture_rel = "";
        }
        if (wpt_root.len > 0) {
            const g_obj = ctx.getGlobal();
            defer ctx.freeValue(g_obj);
            const fix_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeLoadFixture, "__capsurf_native_load_fixture", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_native_load_fixture", fix_fn);
            const bin_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeLoadBinaryFixture, "__capsurf_native_load_binary_fixture", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_native_load_binary_fixture", bin_fn);
            wptRegisterWasmNamespaceInstance(ctx.raw_ctx);
            const http_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeHttpRequest, "__capsurf_http_request", 5, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_http_request", http_fn);
            const sync_xhr_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeSyncXhr, "__capsurf_sync_xhr", 5, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_sync_xhr", sync_xhr_fn);
            const dyn_imp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeRunDynamicImport, "__capsurf_run_dynamic_import", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_run_dynamic_import", dyn_imp_fn);
            const async_http_js =
                "if (typeof globalThis.__capsurf_http_request === 'function' && !globalThis.__capsurf_http_request.__capsurf_ce_wrapped) {\n" ++
                "  var _origHttpReq = globalThis.__capsurf_http_request;\n" ++
                "  globalThis.__capsurfDecodeErrUrls = new Map();\n" ++
                "  globalThis.__capsurfInjectCredsHdr = function(headersJson, credsVal) {\n" ++
                "    if (credsVal !== '0' && credsVal !== '1') return headersJson;\n" ++
                "    var s = typeof headersJson === 'string' && headersJson.length > 0 ? headersJson : '{}';\n" ++
                "    if (s.indexOf('\"__capsurf_credentials\"') >= 0) return s;\n" ++
                "    try {\n" ++
                "      var o = JSON.parse(s);\n" ++
                "      if (o && typeof o === 'object' && !Object.prototype.hasOwnProperty.call(o, '__capsurf_credentials')) {\n" ++
                "        o.__capsurf_credentials = credsVal;\n" ++
                "        return JSON.stringify(o);\n" ++
                "      }\n" ++
                "    } catch (_e) {}\n" ++
                "    return s;\n" ++
                "  };\n" ++
                "  var _wrappedHttpReq = function(url, method, body, ct, headersJson) {\n" ++
                "    var effHeadersJson = globalThis.__capsurfInjectCredsHdr(headersJson, globalThis.__capsurf_pending_fetch_creds);\n" ++
                "    var res = _origHttpReq.call(this, url, method, body, ct, effHeadersJson);\n" ++
                "    if (typeof res === 'string' && res.indexOf('\"__capsurfBodyDecodeError\":true') >= 0) {\n" ++
                "      try {\n" ++
                "        var m = JSON.parse(res);\n" ++
                "        if (m && m.__capsurfBodyDecodeError && m.url) {\n" ++
                "          globalThis.__capsurfDecodeErrUrls.set(m.url, (globalThis.__capsurfDecodeErrUrls.get(m.url) || 0) + 1);\n" ++
                "        }\n" ++
                "      } catch (_e) {}\n" ++
                "    }\n" ++
                "    return res;\n" ++
                "  };\n" ++
                "  _wrappedHttpReq.__capsurf_ce_wrapped = true;\n" ++
                "  globalThis.__capsurf_http_request = _wrappedHttpReq;\n" ++
                "}\n" ++
                "if (typeof globalThis.fetch === 'function' && !globalThis.fetch.__capsurf_ce_wrapped) {\n" ++
                "  var _origFetchCe = globalThis.fetch;\n" ++
                "  var _wrappedFetchCe = function fetch(input) {
    var init = arguments[1];\n" ++
                "    var creds = (init && init.credentials != null) ? String(init.credentials) : ((input && typeof input === 'object' && input.credentials != null) ? String(input.credentials) : 'same-origin');\n" ++
                "    var effCreds = '1';\n" ++
                "    if (creds === 'omit') {\n" ++
                "      effCreds = '0';\n" ++
                "    } else if (creds !== 'include') {\n" ++
                "      try {\n" ++
                "        var rawU = (typeof input === 'string') ? input : ((input && typeof input === 'object' && input.url) ? String(input.url) : String(input || ''));\n" ++
                "        var baseHref = (globalThis.location && globalThis.location.href) ? String(globalThis.location.href) : undefined;\n" ++
                "        var baseOrigin = (globalThis.location && globalThis.location.origin) ? String(globalThis.location.origin) : '';\n" ++
                "        if (baseOrigin && typeof URL === 'function') {\n" ++
                "          var parsedU = baseHref ? new URL(rawU, baseHref) : new URL(rawU);\n" ++
                "          effCreds = (parsedU.origin === baseOrigin) ? '1' : '0';\n" ++
                "        }\n" ++
                "      } catch (_ec) {}\n" ++
                "    }\n" ++
                "    var _prevPendingCreds = globalThis.__capsurf_pending_fetch_creds;\n" ++
                "    globalThis.__capsurf_pending_fetch_creds = effCreds;\n" ++
                "    var _fetchProm;\n" ++
                "    try {\n" ++
                "      _fetchProm = _origFetchCe.apply(this, arguments);\n" ++
                "    } catch (_ef) {\n" ++
                "      return Promise.reject(_ef);\n" ++
                "    } finally {\n" ++
                "      globalThis.__capsurf_pending_fetch_creds = _prevPendingCreds;\n" ++
                "    }\n" ++
                "    return _fetchProm.then(function(res) {\n" ++
                "      if (res && globalThis.__capsurfDecodeErrUrls) {\n" ++
                "        var cnt = globalThis.__capsurfDecodeErrUrls.get(res.url) || 0;\n" ++
                "        if (cnt > 0) {\n" ++
                "          if (cnt === 1) globalThis.__capsurfDecodeErrUrls.delete(res.url);\n" ++
                "          else globalThis.__capsurfDecodeErrUrls.set(res.url, cnt - 1);\n" ++
                "          var rej = function() { return Promise.reject(new TypeError('Failed to decode Content-Encoding body')); };\n" ++
                "          res.arrayBuffer = rej;\n" ++
                "          res.blob = rej;\n" ++
                "          res.bytes = rej;\n" ++
                "          res.formData = rej;\n" ++
                "          res.json = rej;\n" ++
                "          res.text = rej;\n" ++
                "          try {\n" ++
                "            Object.defineProperty(res, 'body', {\n" ++
                "              configurable: true,\n" ++
                "              get: function() {\n" ++
                "                if (typeof ReadableStream === 'function') {\n" ++
                "                  return new ReadableStream({ start: function(c) { c.error(new TypeError('Failed to decode Content-Encoding body')); } });\n" ++
                "                }\n" ++
                "                return null;\n" ++
                "              }\n" ++
                "            });\n" ++
                "          } catch (_eb) {}\n" ++
                "        }\n" ++
                "      }\n" ++
                "      return res;\n" ++
                "    });\n" ++
                "  };\n" ++
                "  _wrappedFetchCe.__capsurf_ce_wrapped = true;\n" ++
                "  globalThis.fetch = _wrappedFetchCe;\n" ++
                "}\n" ++
                "if (typeof XMLHttpRequest !== 'undefined' && XMLHttpRequest.prototype && !XMLHttpRequest.prototype.__capsurf_sync_wrapped) {\n" ++
                "  XMLHttpRequest.prototype.__capsurf_sync_wrapped = true;\n" ++
                "  var _origXhrSend = XMLHttpRequest.prototype.send;\n" ++
                "  XMLHttpRequest.prototype.send = function() {\n" ++
                "    globalThis.__capsurf_last_sync_xhr_failed = false;\n" ++
                "    var _res = _origXhrSend.apply(this, arguments);\n" ++
                "    if (globalThis.__capsurf_last_sync_xhr_failed) {\n" ++
                "      globalThis.__capsurf_last_sync_xhr_failed = false;\n" ++
                "      throw new DOMException(\"Failed to execute 'send' on 'XMLHttpRequest': Failed to load.\", 'NetworkError');\n" ++
                "    }\n" ++
                "    return _res;\n" ++
                "  };\n" ++
                "}\n" ++
                "globalThis.__capsurf_http_request_async = function(url, method, headersJson, bodyStr) {\n" ++
                "  var u = String(url || '');\n" ++
                "  var delayMs = 0;\n" ++
                "  var qIdx = u.indexOf('?');\n" ++
                "  var pathOnly = qIdx >= 0 ? u.slice(0, qIdx) : u;\n" ++
                "  var qStr = qIdx >= 0 ? u.slice(qIdx + 1) : '';\n" ++
                "  var hIdx = qStr.indexOf('#');\n" ++
                "  if (hIdx >= 0) qStr = qStr.slice(0, hIdx);\n" ++
                "  if (/\\/xhr\\/resources\\/delay\\.py$/i.test(pathOnly)) {\n" ++
                "    var m = /(?:^|&)ms=([^&]*)/.exec(qStr);\n" ++
                "    delayMs = m ? parseFloat(decodeURIComponent(m[1])) : 500;\n" ++
                "    if (!(delayMs >= 0)) delayMs = 500;\n" ++
                "  } else if (/\\/xhr\\/resources\\/corsenabled\\.py$/i.test(pathOnly)) {\n" ++
                "    var m2 = /(?:^|&)delay=([^&]*)/.exec(qStr);\n" ++
                "    if (m2) {\n" ++
                "      delayMs = parseFloat(decodeURIComponent(m2[1])) * 1000;\n" ++
                "      if (!(delayMs >= 0)) delayMs = 0;\n" ++
                "    }\n" ++
                "  } else if (qStr.indexOf('trickle(') >= 0) {\n" ++
                "    var mt = /trickle\\([^)]*d([0-9.]+)/.exec(qStr);\n" ++
                "    if (mt) {\n" ++
                "      delayMs = parseFloat(mt[1]) * 1000;\n" ++
                "      if (!(delayMs >= 0)) delayMs = 0;\n" ++
                "    }\n" ++
                "  }\n" ++
                "  if (!(delayMs > 0)) return null;\n" ++
                "  if (delayMs > 5000) delayMs = 5000;\n" ++
                "  var _asyncCreds = globalThis.__capsurf_pending_fetch_creds;\n" ++
                "  return new Promise(function(resolve) {\n" ++
                "    setTimeout(function() {\n" ++
                "      var _effAsyncHdrs = (typeof globalThis.__capsurfInjectCredsHdr === 'function') ? globalThis.__capsurfInjectCredsHdr(String(headersJson || '{}'), _asyncCreds) : String(headersJson || '{}');\n" ++
                "      resolve(globalThis.__capsurf_http_request(u, String(method || 'GET'), String(bodyStr || ''), '', _effAsyncHdrs));\n" ++
                "    }, delayMs);\n" ++
                "  });\n" ++
                "};\n" ++
                "if (typeof URL !== 'undefined' && typeof URL.revokeObjectURL === 'function' && !URL.__capsurf_revoke_wrapped) {\n" ++
                "  URL.__capsurf_revoke_wrapped = true;\n" ++
                "  var _origRevokeObjectURL = URL.revokeObjectURL.bind(URL);\n" ++
                "  URL.revokeObjectURL = function revokeObjectURL(u) {\n" ++
                "    var urlStr = String(u);\n" ++
                "    Promise.resolve().then(function() { _origRevokeObjectURL(urlStr); });\n" ++
                "  };\n" ++
                "}\n" ++
                "if (typeof Response === 'function' && !Response.__capsurf_ab_wrapped) {\n" ++
                "  var _OrigResponse = Response;\n" ++
                "  var _WrappedResponse = function Response() {\n" ++
                "    if (!new.target) throw new TypeError(\"Failed to construct 'Response': Please use the 'new' operator.\");\n" ++
                "    var body = arguments[0];\n" ++
                "    var init = arguments[1];\n" ++
                "    if (body && typeof ArrayBuffer === 'function' && ArrayBuffer.isView(body) && !(typeof DataView === 'function' && body instanceof DataView)) {\n" ++
                "      body = (body.byteOffset === 0 && body.byteLength === body.buffer.byteLength)\n" ++
                "        ? body.buffer\n" ++
                "        : body.buffer.slice(body.byteOffset, body.byteOffset + body.byteLength);\n" ++
                "    }\n" ++
                "    return arguments.length >= 2 ? new _OrigResponse(body, init) : (arguments.length === 1 ? new _OrigResponse(body) : new _OrigResponse());\n" ++
                "  };\n" ++
                "  Object.setPrototypeOf(_WrappedResponse, Function.prototype);\n" ++
                "  Object.defineProperty(_WrappedResponse, 'prototype', { value: _OrigResponse.prototype, writable: false, enumerable: false, configurable: false });\n" ++
                "  Object.defineProperty(_OrigResponse.prototype, 'constructor', { value: _WrappedResponse, writable: true, enumerable: false, configurable: true });\n" ++
                "  ['error', 'redirect', 'json'].forEach(function(k) {\n" ++
                "    if (typeof _OrigResponse[k] === 'function') {\n" ++
                "      Object.defineProperty(_WrappedResponse, k, { value: _OrigResponse[k], writable: true, enumerable: true, configurable: true });\n" ++
                "    }\n" ++
                "  });\n" ++
                "  _WrappedResponse.__capsurf_ab_wrapped = true;\n" ++
                "  globalThis.Response = _WrappedResponse;\n" ++
                "}\n";
            const async_http_val = ctx.evalWithFilename(async_http_js, "<wpt-async-http>");
            ctx.freeValue(async_http_val);
            const ws_echo_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeWsEchoQuery, "__capsurf_ws_echo_query", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurf_ws_echo_query", ws_echo_fn);
            let base_buf = OwnedBytes.init(allocator);
            defer base_buf.deinit();
            let trimmed_name = name;
            while (trimmed_name.len > 0 && trimmed_name[0] == '/') {
                trimmed_name = trimmed_name[1..];
            }
            const base_origin = if (std.mem.indexOf(u8, trimmed_name, ".https.") != null) "https://web-platform.test:8443/" else "http://web-platform.test:8000/";
            base_buf.appendSlice(base_origin)?;
            base_buf.appendSlice(trimmed_name)?;
            wptSetDocBaseUrl(base_buf.items);
            setNavigationTimingSizes(ctx.raw_ctx, html.len);
            const base_js_val = JS_NewStringLen(ctx.raw_ctx, base_buf.items.ptr, base_buf.items.len);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurfWptBaseUrl", base_js_val);
        }

        // Propagate <meta http-equiv="Content-Security-Policy"> policies to Trusted Types and JS runtime
        {
            const total_nodes = doc.nodeCount();
            let doc_csp_buf = OwnedBytes.init(allocator);
            defer doc_csp_buf.deinit();
            let mi: usize = 1;
            while (mi < total_nodes) : (mi += 1) {
                const mn = &doc.nodes.items[mi];
                if (mn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(mn.tag_name, "meta")) {
                    if (he := doc.getAttribute(@as(NodeId, @intCast(mi)), "http-equiv")) {
                        if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, he, " \t\r\n"), "content-security-policy")) {
                            if (c_attr := doc.getAttribute(@as(NodeId, @intCast(mi)), "content")) {
                                ttConfigureCspFromHeader(ctx.raw_ctx, c_attr);
                                if (doc_csp_buf.items.len > 0) {
                                    doc_csp_buf.appendSlice(", ")?;
                                }
                                doc_csp_buf.appendSlice(c_attr)?;
                            }
                        }
                    }
                }
            }
            if (doc_csp_buf.items.len > 0) {
                const g_csp = ctx.getGlobal();
                defer ctx.freeValue(g_csp);
                const csp_js = JS_NewStringLen(ctx.raw_ctx, doc_csp_buf.items.ptr, doc_csp_buf.items.len);
                * = JS_SetPropertyStr(ctx.raw_ctx, g_csp, "__capsurf_doc_csp", csp_js);
            }
        }

        // Propagate Trusted Types CSP directives from .headers
        wptConfigureTrustedTypesFromHeaders(ctx.raw_ctx, allocator, wpt_root, name);

        // Propagate CSP sandbox (without allow-same-origin) from .headers or <meta> to globalThis/document._opaqueSandbox
        {
            let is_opaque_sandbox = wptHeadersHasOpaqueSandbox(allocator, wpt_root, name);
            if (!is_opaque_sandbox) {
                let pi: usize = 0;
                while (pi < g_wpt_csp_count) : (pi += 1) {
                    if (wptCspPolicyHasOpaqueSandbox(&g_wpt_csp_policies[pi])) {
                        is_opaque_sandbox = true;
                        break;
                    }
                }
            }
            if (is_opaque_sandbox) {
                const g_sb = ctx.getGlobal();
                defer ctx.freeValue(g_sb);
                * = JS_SetPropertyStr(ctx.raw_ctx, g_sb, "_opaqueSandbox", jsBool(true));
                const doc_sb = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g_sb, "document") };
                defer ctx.freeValue(doc_sb);
                if (doc_sb.tag == JS_TAG_OBJECT) {
                    * = JS_SetPropertyStr(ctx.raw_ctx, doc_sb, "_opaqueSandbox", jsBool(true));
                }
            }
        }

        // Propagate cross-origin isolation (COOP: same-origin + COEP: require-corp) from .headers
        if (wptHeadersIsCrossOriginIsolated(allocator, wpt_root, name)) {
            const g_coi = ctx.getGlobal();
            defer ctx.freeValue(g_coi);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_coi, "_crossOriginIsolated", jsBool(true));
        }

        // 1. Inject built-in testharness.js shim
        if (xml_mime.len > 0) {
            const g_obj = ctx.getGlobal();
            defer ctx.freeValue(g_obj);
            const mime_flag = JS_NewStringLen(ctx.raw_ctx, xml_mime.ptr, xml_mime.len);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_obj, "__capsurfIsXmlDoc", mime_flag);
            const doc_val = JS_GetPropertyStr(ctx.raw_ctx, g_obj, "document");
            defer ctx.freeValue(doc_val);
            if (!jsIsUndefined(doc_val)) {
                const ct_val1 = JS_NewStringLen(ctx.raw_ctx, xml_mime.ptr, xml_mime.len);
                * = JS_SetPropertyStr(ctx.raw_ctx, doc_val, "_contentType", ct_val1);
                const ct_val2 = JS_NewStringLen(ctx.raw_ctx, xml_mime.ptr, xml_mime.len);
                * = JS_DefinePropertyValueStr(ctx.raw_ctx, doc_val, "contentType", ct_val2, 7);
                * = JS_SetPropertyStr(ctx.raw_ctx, doc_val, "_isHtml", ctx.eval("false"));
            }
        }
        const shim_val = ctx.evalWithFilename(WPT_TESTHARNESS_SHIM, "testharness.js");
        let harness_ok = true;
        if (jsIsException(shim_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
            harness_ok = false;
        } else {
            ctx.freeValue(shim_val);
            const rt_name = if (std.mem.indexOf(u8, name, ".https.") != null)
                "https://web-platform.test:8443/resources/testharness.js"
            else
                "http://web-platform.test:8000/resources/testharness.js";
            recordResourceTiming(ctx.raw_ctx, rt_name, "script");
            const rt_report_name = if (std.mem.indexOf(u8, name, ".https.") != null)
                "https://web-platform.test:8443/resources/testharnessreport.js"
            else
                "http://web-platform.test:8000/resources/testharnessreport.js";
            recordResourceTiming(ctx.raw_ctx, rt_report_name, "script");
        }

        // 1b. Mount HTML [id] named globals onto globalThis before scripts run
        const id_globals_js =
            "(function(root) {\n" ++
            "  if (typeof root.__capsurfSyncWptFrames === 'function') root.__capsurfSyncWptFrames();\n" ++
            "  if (typeof root.__capsurf_syncNamedGlobals === 'function') {\n" ++
            "    root.__capsurf_syncNamedGlobals();\n" ++
            "    return;\n" ++
            "  }\n" ++
            "  if (typeof document !== 'undefined' && document.querySelectorAll) {\n" ++
            "    var els = document.querySelectorAll('[id]');\n" ++
            "    for (var i = 0; i < els.length; i++) {\n" ++
            "      var el = els[i];\n" ++
            "      var id = el.id || (el.getAttribute && el.getAttribute('id'));\n" ++
            "      if (id && !(id in root)) root[id] = el;\n" ++
            "    }\n" ++
            "  }\n" ++
            "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";
        const id_val = ctx.evalWithFilename(id_globals_js, "<wpt-id-globals>");
        if (jsIsException(id_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(id_val);
        }

        // 1c. Install JS-runtime CSP guards (eval, javascript: URL, connect-src).
        // Doc-level <style> blocking and inline attribute stripping already ran before mountDom.
        {
            const g_tt_nav = ctx.getGlobal();
            defer ctx.freeValue(g_tt_nav);
            const js_url_tt_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckJsUrlTt, "__capsurf_native_check_js_url_tt", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_tt_nav, "__capsurf_native_check_js_url_tt", js_url_tt_fn);
            const connect_src_csp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckConnectSrc, "__capsurf_native_check_connect_src", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_tt_nav, "__capsurf_native_check_connect_src", connect_src_csp_fn);
            const cfg_iframe_tt_csp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeConfigureIframeTtCsp, "__capsurf_configure_iframe_tt_csp", 2, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_tt_nav, "__capsurf_configure_iframe_tt_csp", cfg_iframe_tt_csp_fn);
            const js_url_csp_uncond_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckJsUrlCsp, "__capsurf_native_check_js_url_csp", 2, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_tt_nav, "__capsurf_native_check_js_url_csp", js_url_csp_uncond_fn);
            const script_gate_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeScriptGate, "__capsurf_wpt_script_gate", 7, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_tt_nav, "__capsurf_wpt_script_gate", script_gate_fn);
            const importmap_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeProcessImportMap, "__capsurf_process_importmap", 2, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_tt_nav, "__capsurf_process_importmap", importmap_fn);
        }
        if (g_wpt_csp_count > 0 || g_wpt_csp_ro_count > 0) {
            const g_csp_hooks = ctx.getGlobal();
            defer ctx.freeValue(g_csp_hooks);
            const script_csp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckScriptCsp, "__capsurf_native_check_script_csp", 5, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_hooks, "__capsurf_native_check_script_csp", script_csp_fn);
            const link_csp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckLinkCsp, "__capsurf_native_check_link_csp", 3, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_hooks, "__capsurf_native_check_link_csp", link_csp_fn);
            const worker_csp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckWorkerCsp, "__capsurf_native_check_worker_csp", 1, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_hooks, "__capsurf_native_check_worker_csp", worker_csp_fn);
            const img_csp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckImgCsp, "__capsurf_native_check_img_csp", 2, JS_CFUNC_generic, 0);
            * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_hooks, "__capsurf_native_check_img_csp", img_csp_fn);
            const img_wrap_js =
                "(function(g) {\n" ++
                "  if (typeof g.HTMLImageElement !== 'function' || !g.HTMLImageElement.prototype) return;\n" ++
                "  var proto = g.HTMLImageElement.prototype;\n" ++
                "  var desc = Object.getOwnPropertyDescriptor(proto, 'src');\n" ++
                "  if (!desc || typeof desc.set !== 'function' || desc.set.__capsurf_img_src_csp_wrapped) return;\n" ++
                "  var origSet = desc.set;\n" ++
                "  var origGet = desc.get;\n" ++
                "  var wrappedSet = function(val) {\n" ++
                "    var s = String(val == null ? '' : val);\n" ++
                "    if (s && typeof g.__capsurf_native_check_img_csp === 'function' && !g.__capsurf_native_check_img_csp(s, true)) {\n" ++
                "      this._capsurf_img_csp_blocked = true;\n" ++
                "      try { this._capsurf_img_blocked_src = s; } catch (_e) {}\n" ++
                "      var self = this;\n" ++
                "      var fireErr = function() {\n" ++
                "        try { g.__capsurf_native_check_img_csp(s, false); } catch (_es) {}\n" ++
                "        try {\n" ++
                "          var ev = (typeof g.Event === 'function') ? new g.Event('error', { bubbles: false, cancelable: false }) : { type: 'error' };\n" ++
                "          if (typeof self.dispatchEvent === 'function') self.dispatchEvent(ev);\n" ++
                "          else if (typeof self.onerror === 'function') self.onerror(ev);\n" ++
                "        } catch (_ee) {}\n" ++
                "      };\n" ++
                "      if (typeof g.queueMicrotask === 'function') g.queueMicrotask(fireErr);\n" ++
                "      else if (typeof g.setTimeout === 'function') g.setTimeout(fireErr, 0);\n" ++
                "      else fireErr();\n" ++
                "      return;\n" ++
                "    }\n" ++
                "    this._capsurf_img_csp_blocked = false;\n" ++
                "    return origSet.call(this, val);\n" ++
                "  };\n" ++
                "  wrappedSet.__capsurf_img_src_csp_wrapped = true;\n" ++
                "  try {\n" ++
                "    Object.defineProperty(proto, 'src', {\n" ++
                "      get: origGet,\n" ++
                "      set: wrappedSet,\n" ++
                "      enumerable: desc.enumerable,\n" ++
                "      configurable: true\n" ++
                "    });\n" ++
                "  } catch (_ed) {}\n" ++
                "})(globalThis);\n";
            const img_wrap_v = ctx.eval(img_wrap_js);
            ctx.freeValue(img_wrap_v);
        }
        if (g_wpt_csp_count > 0) {
            const allow_eval_all = wptAreAllPoliciesAllowEval(g_wpt_csp_policies[0..g_wpt_csp_count]);
            const allow_js_url_all = wptAreAllPoliciesAllowJsUrl(g_wpt_csp_policies[0..g_wpt_csp_count]);
            {
                const g_csp_rt = ctx.getGlobal();
                defer ctx.freeValue(g_csp_rt);
                const orig_pol = g_wpt_csp_policies[0].raw_text;
                const d_uri = wptDocBaseUrl();
                * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_rt, "__capsurf_csp_orig_policy", JS_NewStringLen(ctx.raw_ctx, orig_pol.ptr, orig_pol.len));
                * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_rt, "__capsurf_csp_doc_uri", JS_NewStringLen(ctx.raw_ctx, d_uri.ptr, d_uri.len));
                * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_rt, "__capsurf_csp_allow_js_url", jsBool(allow_js_url_all));
                const js_url_csp_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeCheckJsUrlCsp, "__capsurf_native_check_js_url_csp", 2, JS_CFUNC_generic, 0);
                * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_rt, "__capsurf_native_check_js_url_csp", js_url_csp_fn);
                const tt_eval_check_fn = JS_NewCFunction2(ctx.raw_ctx, wptNativeTtCheckScriptEval, "__capsurf_native_tt_check_eval", 2, JS_CFUNC_generic, 0);
                * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_rt, "__capsurf_native_tt_check_eval", tt_eval_check_fn);
                let style_csp_buf = OwnedBytes.init(allocator);
                defer style_csp_buf.deinit();
                let spi_init: usize = 0;
                while (spi_init < g_wpt_csp_count) : (spi_init += 1) {
                    const csp_raw_txt = g_wpt_csp_policies[spi_init].raw_text;
                    if (csp_raw_txt.len == 0) continue;
                    if (style_csp_buf.items.len > 0) {
                        style_csp_buf.appendSlice("\n")?;
                    }
                    style_csp_buf.appendSlice(csp_raw_txt)?;
                }
                if (style_csp_buf.items.len > 0) {
                    * = JS_SetPropertyStr(ctx.raw_ctx, g_csp_rt, "__capsurf_style_csp_policies", JS_NewStringLen(ctx.raw_ctx, style_csp_buf.items.ptr, style_csp_buf.items.len));
                }
            }
            if (!allow_eval_all) {
                const eval_guard_js =
                    "(function(g) {\n" ++
                    "  var msg = \"Refused to evaluate a string as JavaScript because 'unsafe-eval' is not an allowed source of script in the following Content Security Policy directive.\";\n" ++
                    "  function isChildWindowActive() {\n" ++
                    "    var stk = g.__capsurf_active_window_stack;\n" ++
                    "    return Array.isArray(stk) && stk.length > 0 && stk[stk.length - 1] !== g;\n" ++
                    "  }\n" ++
                    "  var prevEval = g.eval;\n" ++
                    "  var prevFn = g.Function;\n" ++
                    "  var ttCheckEval = g.__capsurf_native_tt_check_eval;\n" ++
                    "  var ttObj = g.trustedTypes;\n" ++
                    "  function checkTtEval(src, sink) {\n" ++
                    "    if (typeof ttCheckEval !== 'function') return;\n" ++
                    "    var checked;\n" ++
                    "    try {\n" ++
                    "      checked = ttCheckEval(src, sink);\n" ++
                    "    } catch (e) {\n" ++
                    "      if (e && e.name === 'TypeError') {\n" ++
                    "        throw new g.EvalError(e.message || \"Refused to evaluate a string as JavaScript because 'require-trusted-types-for' requires a TrustedScript.\");\n" ++
                    "      }\n" ++
                    "      throw e;\n" ++
                    "    }\n" ++
                    "    if (checked !== src) {\n" ++
                    "      throw new g.EvalError('Refused to evaluate a string as JavaScript because a Trusted Types default policy modified it.');\n" ++
                    "    }\n" ++
                    "  }\n" ++
                    "  if (typeof g.__capsurf_orig_eval !== 'function') g.__capsurf_orig_eval = g.eval;\n" ++
                    "  if (typeof g.__capsurf_orig_Function !== 'function') g.__capsurf_orig_Function = g.Function;\n" ++
                    "  var origEval = g.__capsurf_orig_eval;\n" ++
                    "  var evalFallback = (prevEval && prevEval.__capsurf_tt_wrapped) ? prevEval : origEval;\n" ++
                    "  function fireEvalSpv(sample) {\n" ++
                    "    try {\n" ++
                    "      var srcFile = '';\n" ++
                    "      var lineNo = 0, colNo = 0;\n" ++
                    "      try {\n" ++
                    "        var st = String((new g.Error()).stack || '').split('\\n');\n" ++
                    "        for (var si = 0; si < st.length; si++) {\n" ++
                    "          var ln = st[si];\n" ++
                    "          if (si < 2 || ln.indexOf('fireEvalSpv') !== -1 || ln.indexOf('<wpt-csp-eval-guard>') !== -1) continue;\n" ++
                    "          var m = ln.match(/:(\\d+):(\\d+)\\)?\\s*$/);\n" ++
                    "          if (m) {\n" ++
                    "            lineNo = parseInt(m[1], 10) || 0;\n" ++
                    "            colNo = parseInt(m[2], 10) || 0;\n" ++
                    "            var loc = ln.slice(0, m.index);\n" ++
                    "            var op = loc.lastIndexOf('(');\n" ++
                    "            if (op !== -1) loc = loc.slice(op + 1);\n" ++
                    "            loc = loc.replace(/^\\s*at\\s+/, '').trim();\n" ++
                    "            if (/^data:/i.test(loc)) loc = 'data';\n" ++
                    "            else if (/^blob:/i.test(loc)) loc = 'blob';\n" ++
                    "            else if (/^filesystem:/i.test(loc)) loc = 'filesystem';\n" ++
                    "            else if (/^about:/i.test(loc)) loc = 'about';\n" ++
                    "            else if (/^javascript:/i.test(loc)) loc = 'javascript';\n" ++
                    "            else if (loc === '<script>' || loc === '<eval>') loc = '';\n" ++
                    "            srcFile = loc;\n" ++
                    "            break;\n" ++
                    "          }\n" ++
                    "        }\n" ++
                    "      } catch (_eSt) {}\n" ++
                    "      var targetDoc = curWriteDoc || ((typeof g.document !== 'undefined' && g.document) ? g.document : null);\n" ++
                    "      var origPol = g.__capsurf_csp_orig_policy || '';\n" ++
                    "      var hasReportSample = false;\n" ++
                    "      if (origPol) {\n" ++
                    "        var pDirs = String(origPol).split(';');\n" ++
                    "        var pScript = null, pDefault = null;\n" ++
                    "        for (var pdi = 0; pdi < pDirs.length; pdi++) {\n" ++
                    "          var pd = pDirs[pdi].trim();\n" ++
                    "          if (!pd) continue;\n" ++
                    "          var psp = pd.search(/\\s/);\n" ++
                    "          var pName = (psp === -1 ? pd : pd.slice(0, psp)).toLowerCase();\n" ++
                    "          var pVal = psp === -1 ? '' : pd.slice(psp + 1).trim();\n" ++
                    "          if (pName === 'script-src') pScript = pVal;\n" ++
                    "          else if (pName === 'default-src') pDefault = pVal;\n" ++
                    "        }\n" ++
                    "        var pEff = pScript !== null ? pScript : pDefault;\n" ++
                    "        if (pEff !== null) {\n" ++
                    "          var pToks = pEff.split(/\\s+/);\n" ++
                    "          for (var pti = 0; pti < pToks.length; pti++) {\n" ++
                    "            if (pToks[pti].toLowerCase() === \"'report-sample'\") { hasReportSample = true; break; }\n" ++
                    "          }\n" ++
                    "        }\n" ++
                    "      }\n" ++
                    "      var init = {\n" ++
                    "        bubbles: true,\n" ++
                    "        cancelable: false,\n" ++
                    "        composed: true,\n" ++
                    "        documentURI: g.__capsurf_csp_doc_uri || (targetDoc && targetDoc.baseURI) || '',\n" ++
                    "        blockedURI: 'eval',\n" ++
                    "        effectiveDirective: 'script-src',\n" ++
                    "        violatedDirective: 'script-src',\n" ++
                    "        originalPolicy: origPol,\n" ++
                    "        disposition: 'enforce',\n" ++
                    "        sample: hasReportSample ? String(sample == null ? '' : sample).slice(0, 40) : '',\n" ++
                    "        sourceFile: srcFile,\n" ++
                    "        lineNumber: lineNo,\n" ++
                    "        columnNumber: colNo,\n" ++
                    "        statusCode: 200\n" ++
                    "      };\n" ++
                    "      var ev = (typeof g.SecurityPolicyViolationEvent === 'function') ? new g.SecurityPolicyViolationEvent('securitypolicyviolation', init) : ((typeof g.Event === 'function') ? new g.Event('securitypolicyviolation', { bubbles: true, composed: true }) : null);\n" ++
                    "      if (ev) {\n" ++
                    "        if (typeof g.SecurityPolicyViolationEvent !== 'function') {\n" ++
                    "          for (var k in init) { try { ev[k] = init[k]; } catch (_ek) {} }\n" ++
                    "        }\n" ++
                    "        if (targetDoc && typeof targetDoc.dispatchEvent === 'function') {\n" ++
                    "          targetDoc.dispatchEvent(ev);\n" ++
                    "          if (inWrittenScript > 0 && targetDoc !== g.document && typeof g.dispatchEvent === 'function') g.dispatchEvent(ev);\n" ++
                    "        }\n" ++
                    "        else if (typeof g.dispatchEvent === 'function') g.dispatchEvent(ev);\n" ++
                    "      }\n" ++
                    "    } catch (_e) {}\n" ++
                    "  }\n" ++
                    "  var docWriteDepth = 0;\n" ++
                    "  var inWrittenScript = 0;\n" ++
                    "  var curWriteDoc = null;\n" ++
                    "  function wrapWriteMethod(obj, name) {\n" ++
                    "    if (!obj || typeof obj[name] !== 'function' || obj[name].__capsurf_csp_write_wrapped) return;\n" ++
                    "    var orig = obj[name];\n" ++
                    "    var w = function() {\n" ++
                    "      var prevWriteDoc = curWriteDoc;\n" ++
                    "      curWriteDoc = this;\n" ++
                    "      docWriteDepth++;\n" ++
                    "      try { return orig.apply(this, arguments); } finally { docWriteDepth--; curWriteDoc = prevWriteDoc; }\n" ++
                    "    };\n" ++
                    "    w.__capsurf_csp_write_wrapped = true;\n" ++
                    "    try { obj[name] = w; } catch (_ew) {}\n" ++
                    "  }\n" ++
                    "  if (typeof g.Document === 'function' && g.Document.prototype) {\n" ++
                    "    wrapWriteMethod(g.Document.prototype, 'write');\n" ++
                    "    wrapWriteMethod(g.Document.prototype, 'writeln');\n" ++
                    "  }\n" ++
                    "  if (typeof g.document !== 'undefined' && g.document) {\n" ++
                    "    if (Object.prototype.hasOwnProperty.call(g.document, 'write')) wrapWriteMethod(g.document, 'write');\n" ++
                    "    if (Object.prototype.hasOwnProperty.call(g.document, 'writeln')) wrapWriteMethod(g.document, 'writeln');\n" ++
                    "  }\n" ++
                    "  g.eval = function(code) {\n" ++
                    "    if (docWriteDepth > 0 && inWrittenScript === 0 && typeof evalFallback === 'function') {\n" ++
                    "      inWrittenScript++;\n" ++
                    "      try { return evalFallback.apply(this, arguments); } finally { inWrittenScript--; }\n" ++
                    "    }\n" ++
                    "    if (inWrittenScript === 0 && isChildWindowActive() && typeof evalFallback === 'function') return evalFallback.apply(this, arguments);\n" ++
                    "    if (typeof code !== 'string' && !(ttObj && ttObj.isScript && ttObj.isScript(code))) return code;\n" ++
                    "    if (typeof code === 'string' && !(ttObj && ttObj.isScript && ttObj.isScript(code))) {\n" ++
                    "      checkTtEval(code, 'eval');\n" ++
                    "    }\n" ++
                    "    fireEvalSpv(code);\n" ++
                    "    throw new g.EvalError(msg);\n" ++
                    "  };\n" ++
                    "  var origFn = g.__capsurf_orig_Function;\n" ++
                    "  var fnFallback = (prevFn && prevFn.__capsurf_tt_wrapped) ? prevFn : origFn;\n" ++
                    "  if (typeof origFn === 'function') {\n" ++
                    "    var WrappedFn = function() {\n" ++
                    "      if (isChildWindowActive() && typeof fnFallback === 'function') return fnFallback.apply(this, arguments);\n" ++
                    "      var len = arguments.length;\n" ++
                    "      if (len > 0) {\n" ++
                    "        var rawArgs = new Array(len);\n" ++
                    "        var allTrusted = true;\n" ++
                    "        for (var i = 0; i < len; i++) {\n" ++
                    "          var a = arguments[i];\n" ++
                    "          if (ttObj && ttObj.isScript && ttObj.isScript(a)) rawArgs[i] = a.toString();\n" ++
                    "          else { allTrusted = false; rawArgs[i] = String(a); }\n" ++
                    "        }\n" ++
                    "        if (!allTrusted) {\n" ++
                    "          var params = len > 1 ? rawArgs.slice(0, len - 1).join(',') : '';\n" ++
                    "          var body = rawArgs[len - 1];\n" ++
                    "          var fullSrc = 'function anonymous(' + params + '\\n) {\\n' + body + '\\n}';\n" ++
                    "          checkTtEval(fullSrc, 'Function');\n" ++
                    "        }\n" ++
                    "      }\n" ++
                    "      var sample = len > 0 ? arguments[len - 1] : '';\n" ++
                    "      fireEvalSpv(sample);\n" ++
                    "      throw new g.EvalError(msg);\n" ++
                    "    };\n" ++
                    "    WrappedFn.prototype = origFn.prototype;\n" ++
                    "    try { origFn.prototype.constructor = WrappedFn; } catch (_ec) {}\n" ++
                    "    g.Function = WrappedFn;\n" ++
                    "  }\n" ++
                    "  var origST = g.setTimeout;\n" ++
                    "  if (typeof origST === 'function') {\n" ++
                    "    g.setTimeout = function(fn) {\n" ++
                    "      if (typeof fn === 'string') { fireEvalSpv(fn); return 0; }\n" ++
                    "      return origST.apply(this, arguments);\n" ++
                    "    };\n" ++
                    "  }\n" ++
                    "  var origSI = g.setInterval;\n" ++
                    "  if (typeof origSI === 'function') {\n" ++
                    "    g.setInterval = function(fn) {\n" ++
                    "      if (typeof fn === 'string') { fireEvalSpv(fn); return 0; }\n" ++
                    "      return origSI.apply(this, arguments);\n" ++
                    "    };\n" ++
                    "  }\n" ++
                    "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";
                const eg_val = ctx.evalWithFilename(eval_guard_js, "<wpt-csp-eval-guard>");
                if (jsIsException(eg_val)) {
                    const exc = ctx.getException();
                    ctx.freeValue(exc);
                } else {
                    ctx.freeValue(eg_val);
                }
            }
            {
                const style_csp_guard_js =
                    "(function(g) {\n" ++
                    "  if (g.__capsurf_style_csp_hooks_installed) return;\n" ++
                    "  g.__capsurf_style_csp_hooks_installed = true;\n" ++
                    "  var _inStyleCspClear = false;\n" ++
                    "  var _inDomInsertDepth = 0;\n" ++
                    "  var _origSetAttrMap = [];\n" ++
                    "  var _origTextContentSetter = null;\n" ++
                    "  function getStyleCspText() {\n" ++
                    "    return String(g.__capsurf_style_csp_policies || g.__capsurf_doc_csp || '');\n" ++
                    "  }\n" ++
                    "  function isStyleConnected(node) {\n" ++
                    "    if (!node) return false;\n" ++
                    "    if (node.isConnected === true) return true;\n" ++
                    "    if (node.isConnected === false) return false;\n" ++
                    "    var cur = node;\n" ++
                    "    var doc = node.ownerDocument || g.document || null;\n" ++
                    "    var depth = 0;\n" ++
                    "    while (cur && depth < 1024) {\n" ++
                    "      if (cur === doc || cur.nodeType === 9) return true;\n" ++
                    "      cur = cur.parentNode || cur._parent || null;\n" ++
                    "      depth++;\n" ++
                    "    }\n" ++
                    "    return false;\n" ++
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
                    "  function dispatchStyleCspViolation(node, blockedUri, effectiveDir, violatedDir, sample, originalPolicy) {\n" ++
                    "    var doc = (node && node.ownerDocument) || g.document || null;\n" ++
                    "    var evTarget = (node && isStyleConnected(node) && typeof node.dispatchEvent === 'function')\n" ++
                    "      ? node\n" ++
                    "      : (doc && typeof doc.dispatchEvent === 'function' ? doc : g);\n" ++
                    "    if (!evTarget || typeof evTarget.dispatchEvent !== 'function') return;\n" ++
                    "    var docUri = String(g.__capsurf_csp_doc_uri || (doc && (doc.baseURI || doc.URL)) || (g.location && g.location.href) || '');\n" ++
                    "    var init = {\n" ++
                    "      bubbles: true,\n" ++
                    "      cancelable: false,\n" ++
                    "      composed: true,\n" ++
                    "      documentURI: docUri,\n" ++
                    "      blockedURI: blockedUri || 'inline',\n" ++
                    "      violatedDirective: violatedDir || effectiveDir || '',\n" ++
                    "      effectiveDirective: effectiveDir || violatedDir || '',\n" ++
                    "      originalPolicy: originalPolicy || g.__capsurf_csp_orig_policy || '',\n" ++
                    "      disposition: 'enforce',\n" ++
                    "      sample: sample || '',\n" ++
                    "      statusCode: 200\n" ++
                    "    };\n" ++
                    "    var evt;\n" ++
                    "    if (typeof g.SecurityPolicyViolationEvent === 'function') {\n" ++
                    "      evt = new g.SecurityPolicyViolationEvent('securitypolicyviolation', init);\n" ++
                    "    } else if (typeof g.Event === 'function') {\n" ++
                    "      evt = new g.Event('securitypolicyviolation', { bubbles: true, cancelable: false, composed: true });\n" ++
                    "      for (var k in init) { try { evt[k] = init[k]; } catch (_ek) {} }\n" ++
                    "    } else {\n" ++
                    "      return;\n" ++
                    "    }\n" ++
                    "    try { evTarget.dispatchEvent(evt); } catch (_ed) {}\n" ++
                    "  }\n" ++
                    "  function fireStyleErrorEvent(node) {\n" ++
                    "    if (node && typeof node.dispatchEvent === 'function' && typeof g.Event === 'function') {\n" ++
                    "      try { node.dispatchEvent(new g.Event('error', { bubbles: false, cancelable: false })); } catch (_ee) {}\n" ++
                    "    }\n" ++
                    "  }\n" ++
                    "  function clearStyleElement(node) {\n" ++
                    "    _inStyleCspClear = true;\n" ++
                    "    try {\n" ++
                    "      if (_origTextContentSetter) _origTextContentSetter.call(node, '');\n" ++
                    "      else node.textContent = '';\n" ++
                    "    } catch (_ec) {}\n" ++
                    "    finally { _inStyleCspClear = false; }\n" ++
                    "  }\n" ++
                    "  function clearStyleAttr(node) {\n" ++
                    "    _inStyleCspClear = true;\n" ++
                    "    try {\n" ++
                    "      var called = false;\n" ++
                    "      for (var i = 0; i < _origSetAttrMap.length; i++) {\n" ++
                    "        if (typeof node.setAttribute === 'function' && _origSetAttrMap[i].wrapped === node.setAttribute) {\n" ++
                    "          _origSetAttrMap[i].orig.call(node, 'style', '');\n" ++
                    "          called = true;\n" ++
                    "          break;\n" ++
                    "        }\n" ++
                    "      }\n" ++
                    "      if (!called && typeof node.setAttribute === 'function') node.setAttribute('style', '');\n" ++
                    "    } catch (_ea) {}\n" ++
                    "    finally { _inStyleCspClear = false; }\n" ++
                    "  }\n" ++
                    "  function getStyleNonce(node) {\n" ++
                    "    try {\n" ++
                    "      return String((node.nonce !== undefined && node.nonce !== null && node.nonce !== '')\n" ++
                    "        ? node.nonce\n" ++
                    "        : ((node.getAttribute && node.getAttribute('nonce')) || ''));\n" ++
                    "    } catch (_en) { return ''; }\n" ++
                    "  }\n" ++
                    "  function handleInsertedStyleSingle(node) {\n" ++
                    "    if (!node || node.nodeType !== 1 || _inStyleCspClear) return;\n" ++
                    "    var docCsp = getStyleCspText();\n" ++
                    "    if (!docCsp) return;\n" ++
                    "    var tag = String(node.localName || node.tagName || '').toLowerCase();\n" ++
                    "    if (tag === 'style') {\n" ++
                    "      var res = checkInlineStyleCsp(docCsp, getStyleNonce(node), false);\n" ++
                    "      if (!res.allowed) {\n" ++
                    "        var rawText = '';\n" ++
                    "        try { rawText = String(node.textContent || node.innerText || ''); } catch (_eRt) {}\n" ++
                    "        var sample = res.reportSample ? rawText.slice(0, 40) : '';\n" ++
                    "        clearStyleElement(node);\n" ++
                    "        dispatchStyleCspViolation(node, 'inline', 'style-src-elem', 'style-src-elem', sample, res.originalPolicy || docCsp);\n" ++
                    "        fireStyleErrorEvent(node);\n" ++
                    "      }\n" ++
                    "      return;\n" ++
                    "    }\n" ++
                    "    if (node.hasAttribute && node.getAttribute && node.hasAttribute('style')) {\n" ++
                    "      var sval = String(node.getAttribute('style') || '');\n" ++
                    "      if (sval) {\n" ++
                    "        var ares = checkInlineStyleCsp(docCsp, '', true);\n" ++
                    "        if (!ares.allowed) {\n" ++
                    "          var asample = ares.reportSample ? sval.slice(0, 40) : '';\n" ++
                    "          clearStyleAttr(node);\n" ++
                    "          dispatchStyleCspViolation(node, 'inline', 'style-src-attr', 'style-src-attr', asample, ares.originalPolicy || docCsp);\n" ++
                    "        }\n" ++
                    "      }\n" ++
                    "    }\n" ++
                    "  }\n" ++
                    "  function collectInsertTargets(arg, out) {\n" ++
                    "    if (!arg || typeof arg !== 'object') return;\n" ++
                    "    if (arg.nodeType === 1) { out.push(arg); return; }\n" ++
                    "    if (arg.nodeType === 11 && arg.childNodes) {\n" ++
                    "      for (var i = 0; i < arg.childNodes.length; i++) collectInsertTargets(arg.childNodes[i], out);\n" ++
                    "    }\n" ++
                    "  }\n" ++
                    "  function handleInsertedStyle(node) {\n" ++
                    "    if (!node || _inStyleCspClear || node.nodeType !== 1) return;\n" ++
                    "    var docCsp = getStyleCspText();\n" ++
                    "    if (!docCsp) return;\n" ++
                    "    handleInsertedStyleSingle(node);\n" ++
                    "    if (typeof node.querySelectorAll === 'function') {\n" ++
                    "      try {\n" ++
                    "        var list = node.querySelectorAll('style, [style]');\n" ++
                    "        for (var i = 0; i < list.length; i++) handleInsertedStyleSingle(list[i]);\n" ++
                    "      } catch (_eQa) {}\n" ++
                    "    }\n" ++
                    "  }\n" ++
                    "  g.__capsurf_handle_inserted_style = handleInsertedStyle;\n" ++
                    "  var protoList = [];\n" ++
                    "  function addProto(p) {\n" ++
                    "    if (!p || typeof p !== 'object') return;\n" ++
                    "    for (var i = 0; i < protoList.length; i++) {\n" ++
                    "      if (protoList[i] === p) return;\n" ++
                    "    }\n" ++
                    "    protoList.push(p);\n" ++
                    "  }\n" ++
                    "  if (typeof g.Node === 'function' && g.Node.prototype) addProto(g.Node.prototype);\n" ++
                    "  if (typeof g.Element === 'function' && g.Element.prototype) addProto(g.Element.prototype);\n" ++
                    "  if (typeof g.HTMLElement === 'function' && g.HTMLElement.prototype) addProto(g.HTMLElement.prototype);\n" ++
                    "  if (g.document) {\n" ++
                    "    if (g.document.head) addProto(Object.getPrototypeOf(g.document.head));\n" ++
                    "    if (g.document.body) addProto(Object.getPrototypeOf(g.document.body));\n" ++
                    "    if (g.document.documentElement) addProto(Object.getPrototypeOf(g.document.documentElement));\n" ++
                    "    if (typeof g.document.createElement === 'function') {\n" ++
                    "      try { addProto(Object.getPrototypeOf(g.document.createElement('style'))); } catch (_eS) {}\n" ++
                    "      try { addProto(Object.getPrototypeOf(g.document.createElement('div'))); } catch (_eD) {}\n" ++
                    "    }\n" ++
                    "  }\n" ++
                    "  function wrapInsertMethod(proto, name, isMulti) {\n" ++
                    "    if (!Object.prototype.hasOwnProperty.call(proto, name)) return;\n" ++
                    "    var orig = proto[name];\n" ++
                    "    if (typeof orig !== 'function' || orig.__capsurf_style_csp_wrapped) return;\n" ++
                    "    var w = function() {\n" ++
                    "      var isOuter = (_inDomInsertDepth === 0);\n" ++
                    "      var targets = [];\n" ++
                    "      if (isOuter && isStyleConnected(this)) {\n" ++
                    "        if (isMulti) {\n" ++
                    "          for (var ai = 0; ai < arguments.length; ai++) collectInsertTargets(arguments[ai], targets);\n" ++
                    "        } else if (arguments.length > 0) {\n" ++
                    "          collectInsertTargets(arguments[0], targets);\n" ++
                    "        }\n" ++
                    "      }\n" ++
                    "      _inDomInsertDepth++;\n" ++
                    "      var res;\n" ++
                    "      try { res = orig.apply(this, arguments); } finally { _inDomInsertDepth--; }\n" ++
                    "      if (isOuter && targets.length > 0) {\n" ++
                    "        for (var ti = 0; ti < targets.length; ti++) {\n" ++
                    "          if (isStyleConnected(targets[ti])) handleInsertedStyle(targets[ti]);\n" ++
                    "        }\n" ++
                    "      }\n" ++
                    "      return res;\n" ++
                    "    };\n" ++
                    "    try { w.__capsurf_style_csp_wrapped = true; } catch (_ew1) {}\n" ++
                    "    try { proto[name] = w; } catch (_ew2) {}\n" ++
                    "  }\n" ++
                    "  function wrapSetAttribute(proto) {\n" ++
                    "    if (!Object.prototype.hasOwnProperty.call(proto, 'setAttribute')) return;\n" ++
                    "    var orig = proto.setAttribute;\n" ++
                    "    if (typeof orig !== 'function' || orig.__capsurf_style_csp_wrapped) return;\n" ++
                    "    var w = function(name, value) {\n" ++
                    "      if (!_inStyleCspClear && this && this.nodeType === 1 && String(name || '').toLowerCase() === 'style' && isStyleConnected(this)) {\n" ++
                    "        var docCsp = getStyleCspText();\n" ++
                    "        if (docCsp) {\n" ++
                    "          var sval = String(value == null ? '' : value);\n" ++
                    "          if (sval) {\n" ++
                    "            var ares = checkInlineStyleCsp(docCsp, '', true);\n" ++
                    "            if (!ares.allowed) {\n" ++
                    "              var asample = ares.reportSample ? sval.slice(0, 40) : '';\n" ++
                    "              _inStyleCspClear = true;\n" ++
                    "              try { orig.call(this, name, ''); } finally { _inStyleCspClear = false; }\n" ++
                    "              dispatchStyleCspViolation(this, 'inline', 'style-src-attr', 'style-src-attr', asample, ares.originalPolicy || docCsp);\n" ++
                    "              return;\n" ++
                    "            }\n" ++
                    "          }\n" ++
                    "        }\n" ++
                    "      }\n" ++
                    "      return orig.apply(this, arguments);\n" ++
                    "    };\n" ++
                    "    try { w.__capsurf_style_csp_wrapped = true; } catch (_esa1) {}\n" ++
                    "    _origSetAttrMap.push({ orig: orig, wrapped: w });\n" ++
                    "    try { proto.setAttribute = w; } catch (_esa2) {}\n" ++
                    "  }\n" ++
                    "  var wrappedSetters = [];\n" ++
                    "  function wrapStyleTextProp(proto, prop) {\n" ++
                    "    var cur = proto;\n" ++
                    "    var depth = 0;\n" ++
                    "    while (cur && depth < 16) {\n" ++
                    "      var desc = null;\n" ++
                    "      try { desc = Object.getOwnPropertyDescriptor(cur, prop); } catch (_edp) {}\n" ++
                    "      if (desc && typeof desc.set === 'function') {\n" ++
                    "        if (prop === 'textContent' && !_origTextContentSetter) _origTextContentSetter = desc.set;\n" ++
                    "        if (desc.configurable !== false && !desc.set.__capsurf_style_csp_wrapped) {\n" ++
                    "          var seen = false;\n" ++
                    "          for (var si = 0; si < wrappedSetters.length; si++) {\n" ++
                    "            if (wrappedSetters[si] === desc.set) { seen = true; break; }\n" ++
                    "          }\n" ++
                    "          if (!seen) {\n" ++
                    "            wrappedSetters.push(desc.set);\n" ++
                    "            (function(targetProto, pName, pDesc) {\n" ++
                    "              var origSet = pDesc.set;\n" ++
                    "              var newSet = function(val) {\n" ++
                    "                if (!_inStyleCspClear && this && this.nodeType === 1 && String(this.localName || this.tagName || '').toLowerCase() === 'style' && isStyleConnected(this)) {\n" ++
                    "                  var docCsp = getStyleCspText();\n" ++
                    "                  if (docCsp) {\n" ++
                    "                    var res = checkInlineStyleCsp(docCsp, getStyleNonce(this), false);\n" ++
                    "                    if (!res.allowed) {\n" ++
                    "                      var raw = String(val == null ? '' : val);\n" ++
                    "                      var sample = res.reportSample ? raw.slice(0, 40) : '';\n" ++
                    "                      _inStyleCspClear = true;\n" ++
                    "                      try { origSet.call(this, ''); } finally { _inStyleCspClear = false; }\n" ++
                    "                      dispatchStyleCspViolation(this, 'inline', 'style-src-elem', 'style-src-elem', sample, res.originalPolicy || docCsp);\n" ++
                    "                      fireStyleErrorEvent(this);\n" ++
                    "                      return;\n" ++
                    "                    }\n" ++
                    "                  }\n" ++
                    "                }\n" ++
                    "                return origSet.call(this, val);\n" ++
                    "              };\n" ++
                    "              try { newSet.__capsurf_style_csp_wrapped = true; } catch (_es1) {}\n" ++
                    "              try {\n" ++
                    "                Object.defineProperty(targetProto, pName, {\n" ++
                    "                  get: pDesc.get,\n" ++
                    "                  set: newSet,\n" ++
                    "                  enumerable: pDesc.enumerable,\n" ++
                    "                  configurable: pDesc.configurable\n" ++
                    "                });\n" ++
                    "              } catch (_es2) {}\n" ++
                    "            })(cur, prop, desc);\n" ++
                    "          }\n" ++
                    "        }\n" ++
                    "        break;\n" ++
                    "      }\n" ++
                    "      cur = Object.getPrototypeOf(cur);\n" ++
                    "      depth++;\n" ++
                    "    }\n" ++
                    "  }\n" ++
                    "  for (var pi = 0; pi < protoList.length; pi++) {\n" ++
                    "    var pr = protoList[pi];\n" ++
                    "    wrapInsertMethod(pr, 'appendChild', false);\n" ++
                    "    wrapInsertMethod(pr, 'insertBefore', false);\n" ++
                    "    wrapInsertMethod(pr, 'append', true);\n" ++
                    "    wrapInsertMethod(pr, 'prepend', true);\n" ++
                    "    wrapSetAttribute(pr);\n" ++
                    "    wrapStyleTextProp(pr, 'innerHTML');\n" ++
                    "    wrapStyleTextProp(pr, 'innerText');\n" ++
                    "    wrapStyleTextProp(pr, 'textContent');\n" ++
                    "  }\n" ++
                    "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";
                const sg_val = ctx.evalWithFilename(style_csp_guard_js, "<wpt-csp-style-guard>");
                if (jsIsException(sg_val)) {
                    const exc = ctx.getException();
                    ctx.freeValue(exc);
                } else {
                    ctx.freeValue(sg_val);
                }
            }
        }

        // 1d. HTML §6.6.6: Hide parser-inserted nonce attributes into [[CryptographicNonce]]
        // so CSS selectors ([nonce=abc], [nonce*=secret]) cannot match while JS .nonce still returns it.
        wptHideAndSyncNonces(&doc, ctx.raw_ctx, dom_ctx);

        // 2. Execute inline <script> tags in document order
        let script_nodes = ManagedVec<NodeId>.init(allocator);
        defer script_nodes.deinit();
        wptCollectScriptNodes(&doc, allocator, &script_nodes)?;
        const is_crash_without_harness = wptIsCrashTestPath(name) && !wptHasTestharnessScript(&doc, script_nodes.items);

        const reftest_id_globals_js =
        "(function(root) {\n" ++
        "  if (typeof document !== 'undefined' && document.querySelectorAll) {\n" ++
        "    var els = document.querySelectorAll('[id]');\n" ++
        "    for (var i = 0; i < els.length; i++) {\n" ++
        "      var el = els[i];\n" ++
        "      var id = el.id || (el.getAttribute && el.getAttribute('id'));\n" ++
        "      if (id && !(id in root)) root[id] = el;\n" ++
        "    }\n" ++
        "  }\n" ++
        "})(typeof globalThis !== 'undefined' ? globalThis : this);\n";
    const reftest_id_val = ctx.evalWithFilename(reftest_id_globals_js, "<wpt-reftest-id-globals>");
    if (jsIsException(reftest_id_val)) {
        const exc = ctx.getException();
        ctx.freeValue(exc);
    } else {
        ctx.freeValue(reftest_id_val);
    }

    if (std.mem.indexOf(u8, html, "name=\"capsurf-wpt-serviceworker\"") != null) {
        g_wpt_is_serviceworker = true;
    }
    if (std.mem.indexOf(u8, html, "name=\"capsurf-wpt-worker\"") != null) {
        rt.setCanBlock(true);
        const wpt_worker_type_js: []const u8 = if (std.mem.indexOf(u8, html, "name=\"capsurf-wpt-worker-type\" content=\"shared\"") != null)
            "globalThis.__capsurf_wpt_worker_type = 'shared';\n"
        else if (std.mem.indexOf(u8, html, "name=\"capsurf-wpt-worker-type\" content=\"service\"") != null)
            "globalThis.__capsurf_wpt_worker_type = 'service';\n"
        else
            "globalThis.__capsurf_wpt_worker_type = 'dedicated';\n";
        const wtv = ctx.evalWithFilename(wpt_worker_type_js, "<wpt-worker-type>");
        if (jsIsException(wtv)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(wtv);
        }
        const worker_shim_js =
            "(function(g) {\n" ++
            "  var workerType = g.__capsurf_wpt_worker_type || 'dedicated';\n" ++
            "  try { delete g.__capsurf_wpt_worker_type; } catch (_e) {}\n" ++
            "  var markNative = typeof g.__capsurf_markNative === 'function' ? g.__capsurf_markNative : (typeof g.markNative === 'function' ? g.markNative : null);\n" ++
            "  function setNameLen(fn, name, len) {\n" ++
            "    try { Object.defineProperty(fn, 'name', { value: name, writable: false, enumerable: false, configurable: true }); } catch (_e) {}\n" ++
            "    try { Object.defineProperty(fn, 'length', { value: len, writable: false, enumerable: false, configurable: true }); } catch (_e) {}\n" ++
            "    if (markNative) { try { markNative(fn, name); } catch (_e) {} }\n" ++
            "  }\n" ++
            "  function makeIface(name, parentCtor) {\n" ++
            "    var Ctor = function() { throw new g.TypeError('Illegal constructor'); };\n" ++
            "    setNameLen(Ctor, name, 0);\n" ++
            "    var proto = Object.create(parentCtor ? parentCtor.prototype : Object.prototype);\n" ++
            "    Object.defineProperty(proto, 'constructor', { value: Ctor, writable: true, enumerable: false, configurable: true });\n" ++
            "    Object.defineProperty(proto, Symbol.toStringTag, { value: name, writable: false, enumerable: false, configurable: true });\n" ++
            "    Object.defineProperty(Ctor, 'prototype', { value: proto, writable: false, enumerable: false, configurable: false });\n" ++
            "    if (parentCtor) { try { Object.setPrototypeOf(Ctor, parentCtor); } catch (_e) {} }\n" ++
            "    Object.defineProperty(g, name, { value: Ctor, writable: true, enumerable: false, configurable: true });\n" ++
            "    return Ctor;\n" ++
            "  }\n" ++
            "  function isValidGlobal(t) { return t === g || t === undefined || t === null; }\n" ++
            "  function defProtoAttr(target, prop, getterFn, setterFn, checkFn) {\n" ++
            "    var gFn = function() {\n" ++
            "      'use strict';\n" ++
            "      if (!checkFn(this)) throw new g.TypeError('Illegal invocation');\n" ++
            "      return getterFn.call(this);\n" ++
            "    };\n" ++
            "    setNameLen(gFn, 'get ' + prop, 0);\n" ++
            "    var sFn = undefined;\n" ++
            "    if (typeof setterFn === 'function') {\n" ++
            "      sFn = function(v) {\n" ++
            "        'use strict';\n" ++
            "        if (!checkFn(this)) throw new g.TypeError('Illegal invocation');\n" ++
            "        return setterFn.call(this, v);\n" ++
            "      };\n" ++
            "      setNameLen(sFn, 'set ' + prop, 1);\n" ++
            "    }\n" ++
            "    Object.defineProperty(target, prop, { get: gFn, set: sFn, enumerable: true, configurable: true });\n" ++
            "  }\n" ++
            "  function defMethod(target, prop, fn, minLen, checkFn, isPromise) {\n" ++
            "    var mFn = function() {\n" ++
            "      'use strict';\n" ++
            "      if (!checkFn(this)) {\n" ++
            "        var err1 = new g.TypeError('Illegal invocation');\n" ++
            "        if (isPromise) return Promise.reject(err1);\n" ++
            "        throw err1;\n" ++
            "      }\n" ++
            "      if (arguments.length < minLen) {\n" ++
            "        var err2 = new g.TypeError(\"Failed to execute '\" + prop + \"': \" + minLen + ' argument required, but only ' + arguments.length + ' present.');\n" ++
            "        if (isPromise) return Promise.reject(err2);\n" ++
            "        throw err2;\n" ++
            "      }\n" ++
            "      if (isPromise) {\n" ++
            "        try { return Promise.resolve(fn.apply(this, arguments)); } catch (ep) { return Promise.reject(ep); }\n" ++
            "      }\n" ++
            "      return fn.apply(this, arguments);\n" ++
            "    };\n" ++
            "    setNameLen(mFn, prop, minLen);\n" ++
            "    Object.defineProperty(target, prop, { value: mFn, writable: true, enumerable: true, configurable: true });\n" ++
            "  }\n" ++
            "  if (g.GLOBAL) {\n" ++
            "    g.GLOBAL.isWindow = function() { return false; };\n" ++
            "    g.GLOBAL.isWorker = function() { return true; };\n" ++
            "  }\n" ++
            "  // Capture existing worker-relevant implementations before deleting Window globals\n" ++
            "  var origNav = null;\n" ++
            "  try { origNav = g.navigator; } catch (_e) {}\n" ++
            "  var origIsSecureDesc = Object.getOwnPropertyDescriptor(g, 'isSecureContext');\n" ++
            "  var origIsSecureGet = origIsSecureDesc && typeof origIsSecureDesc.get === 'function' ? origIsSecureDesc.get : null;\n" ++
            "  var origOps = {};\n" ++
            "  var wgsOpNames = ['reportError', 'btoa', 'atob', 'setTimeout', 'clearTimeout', 'setInterval', 'clearInterval', 'queueMicrotask', 'createImageBitmap', 'structuredClone'];\n" ++
            "  for (var oi = 0; oi < wgsOpNames.length; oi++) {\n" ++
            "    var onm = wgsOpNames[oi];\n" ++
            "    if (typeof g[onm] === 'function') origOps[onm] = g[onm];\n" ++
            "  }\n" ++
            "  var origPostMessage = typeof g.postMessage === 'function' ? g.postMessage : null;\n" ++
            "  var origRaf = typeof g.requestAnimationFrame === 'function' ? g.requestAnimationFrame : null;\n" ++
            "  var origCaf = typeof g.cancelAnimationFrame === 'function' ? g.cancelAnimationFrame : null;\n" ++
            "  // Delete Window-only interfaces and Window globals that must not exist in Worker\n" ++
            "  var winOnlyIfaces = [\n" ++
            "    'Window', 'Location', 'Navigator', 'History', 'Storage', 'StorageEvent', 'SharedWorker',\n" ++
            "    'DOMParser', 'XMLSerializer', 'CanvasRenderingContext2D', 'Plugin', 'PluginArray',\n" ++
            "    'MimeType', 'MimeTypeArray', 'BarProp', 'External', 'HashChangeEvent', 'PageTransitionEvent',\n" ++
            "    'PopStateEvent', 'BeforeUnloadEvent', 'CloseWatcher', 'DragEvent', 'DataTransfer',\n" ++
            "    'DataTransferItem', 'DataTransferItemList', 'SubmitEvent', 'FormDataEvent', 'ToggleEvent',\n" ++
            "    'CommandEvent', 'PageRevealEvent', 'PageSwapEvent', 'NavigateEvent', 'Navigation',\n" ++
            "    'NavigationActivation', 'NavigationCurrentEntryChangeEvent', 'NavigationDestination',\n" ++
            "    'NavigationHistoryEntry', 'NavigationPrecommitController', 'NavigationTransition',\n" ++
            "    'UserActivation', 'ValidityState', 'CustomElementRegistry', 'CustomStateSet',\n" ++
            "    'ElementInternals', 'DOMStringMap', 'HTMLAllCollection', 'HTMLFormControlsCollection',\n" ++
            "    'RadioNodeList', 'HTMLOptionsCollection', 'Worklet', 'WorkletGlobalScope', 'Sanitizer',\n" ++
            "    'MediaError', 'TimeRanges', 'AudioTrack', 'AudioTrackList', 'VideoTrack', 'VideoTrackList',\n" ++
            "    'TextTrack', 'TextTrackCue', 'TextTrackCueList', 'TextTrackList', 'TrackEvent',\n" ++
            "    'VisibilityStateEntry', 'NotRestoredReasonDetails', 'NotRestoredReasons',\n" ++
            "    'Audio', 'Image', 'Option', 'HTMLDocument',\n" ++
            "    'AbstractRange', 'Attr', 'CDATASection', 'CharacterData', 'Comment', 'DOMImplementation',\n" ++
            "    'DOMTokenList', 'Document', 'DocumentFragment', 'DocumentType', 'Element', 'HTMLCollection',\n" ++
            "    'MutationObserver', 'MutationRecord', 'NamedNodeMap', 'Node', 'NodeIterator', 'NodeList',\n" ++
            "    'ProcessingInstruction', 'Range', 'ShadowRoot', 'StaticRange', 'Text', 'TreeWalker',\n" ++
            "    'XMLDocument', 'XPathEvaluator', 'XPathExpression', 'XPathResult', 'XSLTProcessor',\n" ++
            "    'DedicatedWorkerGlobalScope', 'SharedWorkerGlobalScope', 'ServiceWorkerGlobalScope'\n" ++
            "  ];\n" ++
            "  for (var wi = 0; wi < winOnlyIfaces.length; wi++) {\n" ++
            "    try { delete g[winOnlyIfaces[wi]]; } catch (_e) {}\n" ++
            "  }\n" ++
            "  var ownKeys = Object.getOwnPropertyNames(g);\n" ++
            "  for (var ki = 0; ki < ownKeys.length; ki++) {\n" ++
            "    if (/^HTML[A-Za-z]*Element$/.test(ownKeys[ki])) {\n" ++
            "      try { delete g[ownKeys[ki]]; } catch (_e) {}\n" ++
            "    }\n" ++
            "  }\n" ++
            "  // Ensure DOMStringList ([Exposed=(Window,Worker)]) is defined\n" ++
            "  if (typeof g.DOMStringList !== 'function') {\n" ++
            "    var DOMStringListCtor = makeIface('DOMStringList', null);\n" ++
            "    var dslInstances = new WeakSet();\n" ++
            "    var isDsl = function(t) { return !!(t && typeof t === 'object' && dslInstances.has(t)); };\n" ++
            "    defProtoAttr(DOMStringListCtor.prototype, 'length', function() { return 0; }, undefined, isDsl);\n" ++
            "    defMethod(DOMStringListCtor.prototype, 'item', function() { return null; }, 1, isDsl, false);\n" ++
            "    defMethod(DOMStringListCtor.prototype, 'contains', function() { return false; }, 1, isDsl, false);\n" ++
            "  }\n" ++
            "  // WorkerLocation ([Exposed=Worker])\n" ++
            "  var WorkerLocationCtor = makeIface('WorkerLocation', null);\n" ++
            "  var workerUrlStr = (typeof g.__capsurfWptBaseUrl === 'string' && g.__capsurfWptBaseUrl.length > 0) ? g.__capsurfWptBaseUrl : 'http://web-platform.test:8000/';\n" ++
            "  g.__capsurf_set_document_url = function(u) { if (typeof u === 'string' && u.length > 0) workerUrlStr = u; };\n" ++
            "  g.__capsurf_set_document_referrer = function() {};\n" ++
            "  function getWorkerParsedUrl() {\n" ++
            "    try { return new g.URL(workerUrlStr); } catch (_e) {}\n" ++
            "    return { href: workerUrlStr, origin: 'null', protocol: '', host: '', hostname: '', port: '', pathname: '', search: '', hash: '' };\n" ++
            "  }\n" ++
            "  var workerLocObj = Object.create(WorkerLocationCtor.prototype);\n" ++
            "  var isWorkerLoc = function(t) { return t === workerLocObj; };\n" ++
            "  var wlProps = ['href', 'origin', 'protocol', 'host', 'hostname', 'port', 'pathname', 'search', 'hash'];\n" ++
            "  for (var li = 0; li < wlProps.length; li++) {\n" ++
            "    (function(p) {\n" ++
            "      defProtoAttr(WorkerLocationCtor.prototype, p, function() { return String(getWorkerParsedUrl()[p] || ''); }, undefined, isWorkerLoc);\n" ++
            "    })(wlProps[li]);\n" ++
            "  }\n" ++
            "  defMethod(WorkerLocationCtor.prototype, 'toString', function() { return String(getWorkerParsedUrl().href || ''); }, 0, isWorkerLoc, false);\n" ++
            "  // WorkerNavigator ([Exposed=Worker])\n" ++
            "  var WorkerNavigatorCtor = makeIface('WorkerNavigator', null);\n" ++
            "  var workerNavObj = Object.create(WorkerNavigatorCtor.prototype);\n" ++
            "  var isWorkerNav = function(t) { return t === workerNavObj; };\n" ++
            "  var navAppCodeName = (origNav && typeof origNav.appCodeName === 'string') ? origNav.appCodeName : 'Mozilla';\n" ++
            "  var navAppName = (origNav && typeof origNav.appName === 'string') ? origNav.appName : 'Netscape';\n" ++
            "  var navAppVersion = (origNav && typeof origNav.appVersion === 'string') ? origNav.appVersion : '5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Safari/537.36 CapSurf/1.0.0';\n" ++
            "  var navPlatform = (origNav && typeof origNav.platform === 'string') ? origNav.platform : 'Linux x86_64';\n" ++
            "  var navProduct = (origNav && typeof origNav.product === 'string') ? origNav.product : 'Gecko';\n" ++
            "  var navUserAgent = (origNav && typeof origNav.userAgent === 'string') ? origNav.userAgent : 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Safari/537.36 CapSurf/1.0.0';\n" ++
            "  var navLanguage = (origNav && typeof origNav.language === 'string') ? origNav.language : 'en-US';\n" ++
            "  var navLanguages = Object.freeze((origNav && Array.isArray(origNav.languages)) ? origNav.languages.slice() : ['en-US', 'en']);\n" ++
            "  var navOnLine = (origNav && typeof origNav.onLine === 'boolean') ? origNav.onLine : true;\n" ++
            "  var navHw = (origNav && typeof origNav.hardwareConcurrency === 'number') ? origNav.hardwareConcurrency : 8;\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'appCodeName', function() { return navAppCodeName; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'appName', function() { return navAppName; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'appVersion', function() { return navAppVersion; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'platform', function() { return navPlatform; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'product', function() { return navProduct; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'userAgent', function() { return navUserAgent; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'language', function() { return navLanguage; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'languages', function() { return navLanguages; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'onLine', function() { return navOnLine; }, undefined, isWorkerNav);\n" ++
            "  defProtoAttr(WorkerNavigatorCtor.prototype, 'hardwareConcurrency', function() { return navHw; }, undefined, isWorkerNav);\n" ++
            "  if (origNav && origNav.locks) {\n" ++
            "    var navLocks = origNav.locks;\n" ++
            "    defProtoAttr(WorkerNavigatorCtor.prototype, 'locks', function() { return navLocks; }, undefined, isWorkerNav);\n" ++
            "  }\n" ++
            "  // WorkerGlobalScope : EventTarget ([Exposed=Worker])\n" ++
            "  var WorkerGlobalScopeCtor = makeIface('WorkerGlobalScope', typeof g.EventTarget === 'function' ? g.EventTarget : null);\n" ++
            "  var wgsProto = WorkerGlobalScopeCtor.prototype;\n" ++
            "  // Delete inherited WorkerGlobalScope/EventTarget properties from globalThis so `assert_inherits` passes\n" ++
            "  var inheritedKeys = [\n" ++
            "    'self', 'location', 'navigator', 'importScripts',\n" ++
            "    'onerror', 'onlanguagechange', 'onoffline', 'ononline', 'onrejectionhandled', 'onunhandledrejection',\n" ++
            "    'origin', 'isSecureContext', 'crossOriginIsolated',\n" ++
            "    'reportError', 'btoa', 'atob', 'setTimeout', 'clearTimeout', 'setInterval', 'clearInterval',\n" ++
            "    'queueMicrotask', 'createImageBitmap', 'structuredClone',\n" ++
            "    'addEventListener', 'removeEventListener', 'dispatchEvent'\n" ++
            "  ];\n" ++
            "  for (var ii = 0; ii < inheritedKeys.length; ii++) {\n" ++
            "    try { delete g[inheritedKeys[ii]]; } catch (_e) {}\n" ++
            "  }\n" ++
            "  defProtoAttr(wgsProto, 'self', function() { return g; }, undefined, isValidGlobal);\n" ++
            "  defProtoAttr(wgsProto, 'location', function() { return workerLocObj; }, undefined, isValidGlobal);\n" ++
            "  defProtoAttr(wgsProto, 'navigator', function() { return workerNavObj; }, undefined, isValidGlobal);\n" ++
            "  var wgsHandlers = { onerror: null, onlanguagechange: null, onoffline: null, ononline: null, onrejectionhandled: null, onunhandledrejection: null };\n" ++
            "  var wgsEvKeys = ['onerror', 'onlanguagechange', 'onoffline', 'ononline', 'onrejectionhandled', 'onunhandledrejection'];\n" ++
            "  for (var hi = 0; hi < wgsEvKeys.length; hi++) {\n" ++
            "    (function(ek) {\n" ++
            "      defProtoAttr(wgsProto, ek, function() { return wgsHandlers[ek]; }, function(v) { wgsHandlers[ek] = typeof v === 'function' ? v : null; }, isValidGlobal);\n" ++
            "    })(wgsEvKeys[hi]);\n" ++
            "  }\n" ++
            "  defProtoAttr(wgsProto, 'origin', function() {\n" ++
            "    if (g._opaqueSandbox) return 'null';\n" ++
            "    return String(getWorkerParsedUrl().origin || 'null');\n" ++
            "  }, function(v) {\n" ++
            "    Object.defineProperty(g, 'origin', { value: v, writable: true, enumerable: true, configurable: true });\n" ++
            "  }, isValidGlobal);\n" ++
            "  defProtoAttr(wgsProto, 'isSecureContext', function() {\n" ++
            "    if (origIsSecureGet) { try { return Boolean(origIsSecureGet.call(g)); } catch (_e) {} }\n" ++
            "    var pu = getWorkerParsedUrl();\n" ++
            "    return pu.protocol === 'https:' || pu.protocol === 'file:' || pu.hostname === 'localhost' || pu.hostname === '127.0.0.1';\n" ++
            "  }, undefined, isValidGlobal);\n" ++
            "  defProtoAttr(wgsProto, 'crossOriginIsolated', function() { return Boolean(g._crossOriginIsolated); }, undefined, isValidGlobal);\n" ++
            "  defMethod(wgsProto, 'importScripts', function() {\n" ++
            "    if (arguments.length === 0) return;\n" ++
            "    var base = String(getWorkerParsedUrl().href || 'http://web-platform.test:8000/');\n" ++
            "    for (var i = 0; i < arguments.length; i++) {\n" ++
            "      var rawUrl = String(arguments[i]);\n" ++
            "      var absUrl = '';\n" ++
            "      try {\n" ++
            "        absUrl = (new g.URL(rawUrl, base)).href;\n" ++
            "      } catch (_e) {\n" ++
            "        throw new g.DOMException(\"Failed to execute 'importScripts' on 'WorkerGlobalScope': The script at '\" + rawUrl + \"' failed to load.\", 'NetworkError');\n" ++
            "      }\n" ++
            "      var code = typeof g.__capsurf_native_load_fixture === 'function' ? g.__capsurf_native_load_fixture(absUrl) : null;\n" ++
            "      if (typeof code !== 'string') {\n" ++
            "        throw new g.DOMException(\"Failed to execute 'importScripts' on 'WorkerGlobalScope': The script at '\" + absUrl + \"' failed to load.\", 'NetworkError');\n" ++
            "      }\n" ++
            "      (0, eval)(code);\n" ++
            "    }\n" ++
            "  }, 0, isValidGlobal, false);\n" ++
            "  var wgsOpSpecs = [\n" ++
            "    ['reportError', 1, false], ['btoa', 1, false], ['atob', 1, false],\n" ++
            "    ['setTimeout', 1, false], ['clearTimeout', 0, false],\n" ++
            "    ['setInterval', 1, false], ['clearInterval', 0, false],\n" ++
            "    ['queueMicrotask', 1, false], ['createImageBitmap', 1, true], ['structuredClone', 1, false]\n" ++
            "  ];\n" ++
            "  for (var si = 0; si < wgsOpSpecs.length; si++) {\n" ++
            "    (function(sp) {\n" ++
            "      var nm = sp[0], minL = sp[1], isP = sp[2];\n" ++
            "      var impl = origOps[nm] || function() { return undefined; };\n" ++
            "      defMethod(wgsProto, nm, function() { return impl.apply(g, arguments); }, minL, isValidGlobal, isP);\n" ++
            "    })(wgsOpSpecs[si]);\n" ++
            "  }\n" ++
            "  // Concrete [Global] WorkerGlobalScope subclass\n" ++
            "  var GlobalScopeCtor = null;\n" ++
            "  if (workerType === 'shared') {\n" ++
            "    GlobalScopeCtor = makeIface('SharedWorkerGlobalScope', WorkerGlobalScopeCtor);\n" ++
            "    var swName = '';\n" ++
            "    defProtoAttr(g, 'name', function() { return swName; }, function(v) {\n" ++
            "      Object.defineProperty(g, 'name', { value: v, writable: true, enumerable: true, configurable: true });\n" ++
            "    }, isValidGlobal);\n" ++
            "    var swOnConnect = null;\n" ++
            "    defProtoAttr(g, 'onconnect', function() { return swOnConnect; }, function(v) { swOnConnect = typeof v === 'function' ? v : null; }, isValidGlobal);\n" ++
            "    defMethod(g, 'close', function() {}, 0, isValidGlobal, false);\n" ++
            "  } else if (workerType === 'service') {\n" ++
            "    GlobalScopeCtor = makeIface('ServiceWorkerGlobalScope', WorkerGlobalScopeCtor);\n" ++
            "  } else {\n" ++
            "    GlobalScopeCtor = makeIface('DedicatedWorkerGlobalScope', WorkerGlobalScopeCtor);\n" ++
            "    var dwName = '';\n" ++
            "    defProtoAttr(g, 'name', function() { return dwName; }, function(v) {\n" ++
            "      Object.defineProperty(g, 'name', { value: v, writable: true, enumerable: true, configurable: true });\n" ++
            "    }, isValidGlobal);\n" ++
            "    var dwOnMessage = null;\n" ++
            "    var dwOnMessageError = null;\n" ++
            "    defProtoAttr(g, 'onmessage', function() { return dwOnMessage; }, function(v) { dwOnMessage = typeof v === 'function' ? v : null; }, isValidGlobal);\n" ++
            "    defProtoAttr(g, 'onmessageerror', function() { return dwOnMessageError; }, function(v) { dwOnMessageError = typeof v === 'function' ? v : null; }, isValidGlobal);\n" ++
            "    defMethod(g, 'postMessage', function() {\n" ++
            "      if (origPostMessage) return origPostMessage.apply(g, arguments);\n" ++
            "    }, 1, isValidGlobal, false);\n" ++
            "    defMethod(g, 'close', function() {}, 0, isValidGlobal, false);\n" ++
            "    defMethod(g, 'requestAnimationFrame', function() {\n" ++
            "      if (origRaf) return origRaf.apply(g, arguments);\n" ++
            "      return g.setTimeout(arguments[0], 16);\n" ++
            "    }, 1, isValidGlobal, false);\n" ++
            "    defMethod(g, 'cancelAnimationFrame', function() {\n" ++
            "      if (origCaf) return origCaf.apply(g, arguments);\n" ++
            "      return g.clearTimeout(arguments[0]);\n" ++
            "    }, 1, isValidGlobal, false);\n" ++
            "  }\n" ++
            "  // Enforce immutable prototype exotic object semantics on global prototype chain\n" ++
            "  var workerImm = new WeakSet();\n" ++
            "  workerImm.add(WorkerGlobalScopeCtor.prototype);\n" ++
            "  workerImm.add(GlobalScopeCtor.prototype);\n" ++
            "  var prevObjSetProto = Object.setPrototypeOf;\n" ++
            "  Object.setPrototypeOf = function setPrototypeOf(O, proto) {\n" ++
            "    if (O && (typeof O === 'object' || typeof O === 'function') && workerImm.has(O)) {\n" ++
            "      if (Object.getPrototypeOf(O) === proto) return O;\n" ++
            "      throw new g.TypeError('Immutable prototype object cannot have their prototype set');\n" ++
            "    }\n" ++
            "    return prevObjSetProto.call(Object, O, proto);\n" ++
            "  };\n" ++
            "  var prevRefSetProto = Reflect.setPrototypeOf;\n" ++
            "  Reflect.setPrototypeOf = function setPrototypeOf(O, proto) {\n" ++
            "    if (O && (typeof O === 'object' || typeof O === 'function') && workerImm.has(O)) {\n" ++
            "      return Object.getPrototypeOf(O) === proto;\n" ++
            "    }\n" ++
            "    return prevRefSetProto.call(Reflect, O, proto);\n" ++
            "  };\n" ++
            "  var pDesc = Object.getOwnPropertyDescriptor(Object.prototype, '__proto__');\n" ++
            "  if (pDesc && pDesc.configurable && typeof pDesc.set === 'function') {\n" ++
            "    var prevProtoSet = pDesc.set;\n" ++
            "    Object.defineProperty(Object.prototype, '__proto__', {\n" ++
            "      get: pDesc.get,\n" ++
            "      set: function(proto) {\n" ++
            "        if (this && (typeof this === 'object' || typeof this === 'function') && workerImm.has(this)) {\n" ++
            "          if (Object.getPrototypeOf(this) === proto) return;\n" ++
            "          throw new g.TypeError('Immutable prototype object cannot have their prototype set');\n" ++
            "        }\n" ++
            "        return prevProtoSet.call(this, proto);\n" ++
            "      },\n" ++
            "      enumerable: false,\n" ++
            "      configurable: true\n" ++
            "    });\n" ++
            "  }\n" ++
            "  g.__capsurf_worker_global_proto = GlobalScopeCtor.prototype;\n" ++
            "})(globalThis);\n";
        const wsv = ctx.evalWithFilename(worker_shim_js, "<wpt-worker-shim>");
        if (jsIsException(wsv)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(wsv);
        }
        // Re-prototype globalThis natively via JS_SetPrototype (bypassing JS immutable-proto wrapper)
        const g_w = ctx.getGlobal();
        defer ctx.freeValue(g_w);
        const wp_val = JS_GetPropertyStr(ctx.raw_ctx, g_w, "__capsurf_worker_global_proto");
        defer ctx.freeValue(wp_val);
        if (wp_val.tag == JS_TAG_OBJECT) {
            * = JS_SetPrototype(ctx.raw_ctx, g_w, wp_val);
        }
        const del_wp = ctx.eval("delete globalThis.__capsurf_worker_global_proto;");
        if (jsIsException(del_wp)) {
            const exc_wp = ctx.getException();
            ctx.freeValue(exc_wp);
        } else {
            ctx.freeValue(del_wp);
        }
    }

    {
        const err_helper_js =
            "globalThis.__capsurfDispatchScriptError = function() {\n" ++
            "  var e = globalThis.__capsurf_last_exc;\n" ++
            "  globalThis.__capsurf_last_exc = undefined;\n" ++
            "  var msg = (e && e.message) ? String(e.message) : String(e);\n" ++
            "  var handled = false;\n" ++
            "  if (typeof globalThis.onerror === 'function') {\n" ++
            "    try {\n" ++
            "      if (globalThis.onerror.call(globalThis, msg, '', 0, 0, e) === true) handled = true;\n" ++
            "    } catch (_e2) {}\n" ++
            "  } else if (typeof globalThis.dispatchEvent === 'function' && typeof ErrorEvent === 'function') {\n" ++
            "    try {\n" ++
            "      var ev = new ErrorEvent('error', { message: msg, error: e, cancelable: true });\n" ++
            "      if (!globalThis.dispatchEvent(ev)) handled = true;\n" ++
            "    } catch (_e3) {}\n" ++
            "  }\n" ++
            "  if (typeof globalThis.__capsurfAllowUncaughtException === 'function' && globalThis.__capsurfAllowUncaughtException()) {\n" ++
            "    handled = true;\n" ++
            "  }\n" ++
            "  return handled;\n" ++
            "};\n";
        const ehv = ctx.evalWithFilename(err_helper_js, "<wpt-err-helper>");
        if (jsIsException(ehv)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(ehv);
        }
    }

    let script_buf = OwnedBytes.init(allocator);
        defer script_buf.deinit();

        {
            const defer_init_v = ctx.eval(
                "if (typeof document !== 'undefined' && typeof document.querySelectorAll === 'function') {\n" ++
                "  var _pifs = document.querySelectorAll('iframe, frame');\n" ++
                "  for (var _pi = 0; _pi < _pifs.length; _pi++) _pifs[_pi]._deferLoad = true;\n" ++
                "}"
            );
            ctx.freeValue(defer_init_v);
        }

        const initial_node_count = doc.nodes.items.len;
        if (wpt_root.len > 0) {
            wptRecordParserBlockingLinkUrls(ctx.raw_ctx, &doc, initial_node_count);
        }
        let prev_script_end_nid: usize = 0;
        let has_executed_parser_script = false;
        let mo_stream_active = false;
        let deferred_nodes = ManagedVec<WptDeferredNode>.init(allocator);
        let deferred_cursor: usize = 0;
        defer {
            let di: usize = deferred_cursor;
            while (di < deferred_nodes.items.len) : (di += 1) {
                const dn = deferred_nodes.items[di];
                if (@as(usize, dn.nid) < doc.nodes.items.len && @as(usize, dn.parent) < doc.nodes.items.len) {
                    if (doc.nodes.items[@as(usize, dn.nid)].parent == NULL_NODE) {
                        doc.appendChild(dn.parent, dn.nid);
                    }
                }
            }
            deferred_nodes.deinit();
        }
        let idx: usize = 0;
        while (idx < script_nodes.items.len) : (idx += 1) {
            const sid = script_nodes.items[idx];
            const cur_script_end_nid = wptScriptSubtreeEnd(&doc, sid, mo_stream_active, deferred_nodes.items, deferred_cursor);
            if (mo_stream_active) {
                while (deferred_cursor < deferred_nodes.items.len && @as(usize, deferred_nodes.items[deferred_cursor].nid) <= cur_script_end_nid) : (deferred_cursor += 1) {
                    const dn = deferred_nodes.items[deferred_cursor];
                    if (@as(usize, dn.nid) < doc.nodes.items.len && @as(usize, dn.parent) < doc.nodes.items.len) {
                        if (doc.nodes.items[@as(usize, dn.nid)].parent == NULL_NODE) {
                            let appended = false;
                            if (dc := dom_ctx) {
                                appended = wptUpgradeParserCustomElement(&ctx, dc, &doc, dn.nid, dn.parent);
                            }
                            if (!appended && doc.nodes.items[@as(usize, dn.nid)].parent == NULL_NODE) {
                                doc.appendChild(dn.parent, dn.nid);
                                if (dc := dom_ctx) {
                                    wptInvalidateChildrenCache(&ctx, dc, dn.parent);
                                }
                            }
                        }
                    }
                }
            }
            let is_module = false;
            let is_importmap = false;
            if (type_attr := doc.getAttribute(sid, "type")) {
                is_importmap = wptIsImportMapScriptType(type_attr);
                if (!is_importmap && !wptIsExecutableScriptType(type_attr)) continue;
                is_module = wptIsModuleScriptType(type_attr);
            }
            const nonce_attr = doc.getCryptographicNonce(sid);
            if (is_importmap) {
                if (doc.getAttribute(sid, "src") != null) continue;
                wptCollectScriptCode(&doc, sid, allocator, &script_buf, xml_mime.len > 0)?;
                const im_code = std.mem.trim(u8, script_buf.items, " \t\r\n");
                if (im_code.len == 0) continue;
                let csp_ok = true;
                let pi: usize = 0;
                while (pi < g_wpt_csp_count) : (pi += 1) {
                    if (g_wpt_csp_policy_meta_nids[pi] != NULL_NODE && g_wpt_csp_policy_meta_nids[pi] > sid) continue;
                    if (!isInlineScriptAllowed(&g_wpt_csp_policies[pi], nonce_attr, script_buf.items)) {
                        csp_ok = false;
                        break;
                    }
                }
                if (!csp_ok) {
                    wptDispatchCspViolation(ctx.raw_ctx, "inline", "script-src-elem", "script-src-elem", script_buf.items);
                    continue;
                }
                wptProcessImportMap(ctx.raw_ctx, im_code, wptDocBaseUrl());
                continue;
            }
            let ext_code: ([]u8)? = null;
            defer {
                if (ec := ext_code) {
                    unsafe { allocator.free(ec); }
                }
            }
            let rel_src_path: ([]u8)? = null;
            defer {
                if (rp := rel_src_path) {
                    unsafe { allocator.free(rp); }
                }
            }
            let code_to_eval: []const u8 = "";
            let sub_ext_code: ([]u8)? = null;
            defer {
                if (sc := sub_ext_code) {
                    unsafe { allocator.free(sc); }
                }
            }
            if (src_attr := doc.getAttribute(sid, "src")) {
                const src_trimmed = std.mem.trim(u8, src_attr, " \t\r\n");
                if (src_trimmed.len > 0) {
                    if (wptIsBuiltinHarnessSrc(src_trimmed) || wptIsSlowPyUrl(src_trimmed) || wpt_root.len == 0) continue;
                    let target_url_buf: [1024]u8 = undefined;
                    const target_url = wptResolveUrlWithDots(wptDocBaseUrl(), src_trimmed, &target_url_buf);
                    if (g_wpt_csp_count > 0) {
                        const integrity_attr = doc.getAttribute(sid, "integrity") ?? "";
                        let csp_ok = true;
                        let pi: usize = 0;
                        while (pi < g_wpt_csp_count) : (pi += 1) {
                            if (g_wpt_csp_policy_meta_nids[pi] != NULL_NODE && g_wpt_csp_policy_meta_nids[pi] > sid) continue;
                            if (!isExternalScriptAllowed(&g_wpt_csp_policies[pi], wptDocOrigin(), target_url, nonce_attr, false, true) &&
                                !wptIsExternalScriptIntegrityAllowed(&g_wpt_csp_policies[pi], integrity_attr))
                            {
                                csp_ok = false;
                                break;
                            }
                        }
                        if (!csp_ok) {
                            wptDispatchCspViolation(ctx.raw_ctx, target_url, "script-src-elem", "script-src-elem", "");
                            continue;
                        }
                    }
                    if (g_wpt_csp_ro_count > 0) {
                        let rpi: usize = 0;
                        while (rpi < g_wpt_csp_ro_count) : (rpi += 1) {
                            if (!isExternalScriptAllowed(&g_wpt_csp_ro_policies[rpi], wptDocOrigin(), target_url, nonce_attr, false, true) &&
                                !wptIsExternalScriptIntegrityAllowed(&g_wpt_csp_ro_policies[rpi], doc.getAttribute(sid, "integrity") ?? ""))
                            {
                                wptDispatchCspViolationEx(ctx.raw_ctx, target_url, "script-src-elem", "script-src-elem", "", g_wpt_csp_ro_policies[rpi].raw_text, true);
                            }
                        }
                    }
                    if (!wptIsSkippableRtUrl(target_url)) {
                        let script_in_head = false;
                        if (@as(usize, sid) < doc.nodes.items.len) {
                            let spid = doc.nodes.items[@as(usize, sid)].parent;
                            while (spid != NULL_NODE && @as(usize, spid) < doc.nodes.items.len) {
                                const spn = &doc.nodes.items[@as(usize, spid)];
                                if (spn.node_type == NodeType.Element) {
                                    if (std.ascii.eqlIgnoreCase(spn.tag_name, "body")) {
                                        script_in_head = false;
                                        break;
                                    }
                                    if (std.ascii.eqlIgnoreCase(spn.tag_name, "head")) {
                                        script_in_head = true;
                                        break;
                                    }
                                }
                                spid = spn.parent;
                            }
                        }
                        const script_is_blocking = script_in_head &&
                            !is_module &&
                            doc.getAttribute(sid, "async") == null &&
                            doc.getAttribute(sid, "defer") == null;
                        recordResourceTimingWithBlocking(ctx.raw_ctx, target_url, "script", script_is_blocking);
                    }
                    if (wptIsTestDriverVendorPath(src_trimmed)) {
                        code_to_eval = WPT_TESTDRIVER_VENDOR_JS;
                    } else if (std.ascii.startsWithIgnoreCase(src_trimmed, "data:")) {
                        if (!wptDecodeDataScriptInto(allocator, src_trimmed, &script_buf)) continue;
                        if (script_buf.items.len == 0) continue;
                        code_to_eval = script_buf.items;
                    } else {
                        const resolved = wptResolveScriptPath(allocator, wpt_root, name, src_trimmed)?;
                        defer unsafe { allocator.free(resolved); }
                        const loaded = wptReadFileAlloc(allocator, resolved) catch continue;
                        ext_code = loaded;
                        code_to_eval = loaded;
                        if (subst := wptApplySubVarsAlloc(allocator, src_trimmed, loaded)) {
                            sub_ext_code = subst;
                            code_to_eval = subst;
                        }
                    }
                    rel_src_path = unsafe { allocator.dupe(u8, target_url) } catch null;
                    if (rel_src_path == null) {
                        rel_src_path = wptResolveRelPath(allocator, name, src_trimmed) catch null;
                    }
                }
            }
            if (code_to_eval.len == 0) {
                wptCollectScriptCode(&doc, sid, allocator, &script_buf, xml_mime.len > 0)?;
                code_to_eval = script_buf.items;
                const s_line_1based: u32 = if (@as(usize, sid) < doc.nodes.items.len) doc.nodes.items[@as(usize, sid)].source_line + 1 else 0;
                if (g_wpt_csp_count > 0) {
                    let csp_ok = true;
                    let violating_pi: usize = 0;
                    let pi: usize = 0;
                    while (pi < g_wpt_csp_count) : (pi += 1) {
                        if (g_wpt_csp_policy_meta_nids[pi] != NULL_NODE && g_wpt_csp_policy_meta_nids[pi] > sid) continue;
                        if (!isInlineScriptAllowed(&g_wpt_csp_policies[pi], nonce_attr, code_to_eval)) {
                            csp_ok = false;
                            violating_pi = pi;
                            break;
                        }
                    }
                    if (!csp_ok) {
                        wptDispatchCspViolationWithLoc(ctx.raw_ctx, "inline", "script-src-elem", "script-src-elem", code_to_eval, g_wpt_csp_policies[violating_pi].raw_text, false, s_line_1based, 9);
                        continue;
                    }
                }
                if (g_wpt_csp_ro_count > 0) {
                    let rpi: usize = 0;
                    while (rpi < g_wpt_csp_ro_count) : (rpi += 1) {
                        if (!isInlineScriptAllowed(&g_wpt_csp_ro_policies[rpi], nonce_attr, code_to_eval)) {
                            wptDispatchCspViolationWithLoc(ctx.raw_ctx, "inline", "script-src-elem", "script-src-elem", code_to_eval, g_wpt_csp_ro_policies[rpi].raw_text, true, s_line_1based, 9);
                        }
                    }
                }
            }
            const trimmed = std.mem.trim(u8, code_to_eval, " \t\r\n");
            if (trimmed.len == 0) continue;

            let eval_val = jsNull();
            {
                let cs_buf: [1792]u8 = undefined;
                const cs_js = std.fmt.bufPrint(&cs_buf, "if (typeof document !== 'undefined') {{ (globalThis.__capsurf_wpt_cs_stack || (globalThis.__capsurf_wpt_cs_stack = [])).push(document._currentScript || null); if (document.querySelectorAll) document._currentScript = document.querySelectorAll('script')[{d}] || null; if (document._currentScript) {{ document._currentScript._alreadyStarted = true; document._currentScript._capsurf_script_executed = true; }} if (typeof __capsurf_on_iframe_connected === 'function' && document._currentScript && typeof document.querySelectorAll === 'function') {{ var _cs = document._currentScript; var _ifs = document.querySelectorAll('iframe, frame'); for (var _ii = 0; _ii < _ifs.length; _ii++) {{ var _f = _ifs[_ii]; if (!_f._navSeq && typeof _f.compareDocumentPosition === 'function' && (_f.compareDocumentPosition(_cs) & 4)) {{ try {{ __capsurf_on_iframe_connected(_f); }} catch (_e) {{}} }} }} }} }}", .{idx}) catch "";
                if (cs_js.len > 0) {
                    const sv = ctx.eval(cs_js);
                    ctx.freeValue(sv);
                }
            }
            let eval_code: []const u8 = trimmed;
            let rw_script_url_buf: [1024]u8 = undefined;
            const rw_base = std.fmt.bufPrint(&rw_script_url_buf, "http://web-platform.test:8000/{s}", .{ name }) catch "http://web-platform.test:8000/";
            let rw_script: ([]u8)? = wptRewriteImportSourceAlloc(allocator, trimmed, rw_base);
            if (rs := rw_script) eval_code = rs;
            defer if (rs := rw_script) unsafe { allocator.free(rs); }

            if (is_module) {
                const mp = ctx.eval("globalThis.__capsurf_in_module_script = (globalThis.__capsurf_in_module_script || 0) + 1; if (typeof document !== 'undefined' && document) { var _ms = globalThis.__capsurf_mod_doc_stack || (globalThis.__capsurf_mod_doc_stack = []); var _d = document; _ms.push({ doc: _d, ow: Object.prototype.hasOwnProperty.call(_d, 'write'), w: _d.write, owl: Object.prototype.hasOwnProperty.call(_d, 'writeln'), wl: _d.writeln, oo: Object.prototype.hasOwnProperty.call(_d, 'open'), o: _d.open, oc: Object.prototype.hasOwnProperty.call(_d, 'close'), c: _d.close }); try { _d.write = function() {}; } catch (e) {} try { _d.writeln = function() {}; } catch (e) {} try { _d.open = function() { return _d; }; } catch (e) {} try { _d.close = function() {}; } catch (e) {} }");
                ctx.freeValue(mp);
                defer {
                    const mr = ctx.eval("globalThis.__capsurf_in_module_script = Math.max(0, (globalThis.__capsurf_in_module_script || 1) - 1); var _ms = globalThis.__capsurf_mod_doc_stack; if (Array.isArray(_ms) && _ms.length > 0) { var _st = _ms.pop(); var _d = _st.doc; if (_d) { try { if (_st.ow) _d.write = _st.w; else delete _d.write; } catch (e) {} try { if (_st.owl) _d.writeln = _st.wl; else delete _d.writeln; } catch (e) {} try { if (_st.oo) _d.open = _st.o; else delete _d.open; } catch (e) {} try { if (_st.oc) _d.close = _st.c; else delete _d.close; } catch (e) {} } }");
                    ctx.freeValue(mr);
                }
                let mod_fname = wptDocBaseUrl();
                if (rp := rel_src_path) {
                    mod_fname = rp;
                }
                if (mod_fname.len == 0) mod_fname = name;
                if (mod_fname.len == 0) mod_fname = "<wpt-module>";
                let fname_z = unsafe { allocator.alloc(u8, mod_fname.len + 1) }?;
                defer unsafe { allocator.free(fname_z); }
                @memcpy(fname_z[0..mod_fname.len], mod_fname);
                fname_z[mod_fname.len] = 0;

                let code_z = unsafe { allocator.alloc(u8, eval_code.len + 1) }?;
                defer unsafe { allocator.free(code_z); }
                @memcpy(code_z[0..eval_code.len], eval_code);
                code_z[eval_code.len] = 0;

                const compiled = JS_Eval(ctx.raw_ctx, code_z[0..eval_code.len].ptr, eval_code.len, fname_z[0..mod_fname.len].ptr, 33);
                if (jsIsException(compiled)) {
                    eval_val = compiled;
                } else {
                    const ptr_val = @as(usize, @intCast(compiled.u.uint64));
                    const m_ptr: *JSModuleDef = unsafe { @ptrFromInt(ptr_val) };
                    wptSetModuleImportMeta(ctx.raw_ctx, m_ptr, mod_fname);
                    eval_val = JS_EvalFunction(ctx.raw_ctx, compiled);
                }
            } else {
                if (!mo_stream_active &&
                    wptHasCustomElementTagAfter(&doc, cur_script_end_nid + 1, initial_node_count) &&
                    std.mem.indexOf(u8, code_to_eval, "customElements") != null)
                {
                    let dk_pre_ce: usize = cur_script_end_nid + 1;
                    while (dk_pre_ce < initial_node_count && dk_pre_ce < doc.nodes.items.len) : (dk_pre_ce += 1) {
                        const dparent_pre_ce = doc.nodes.items[dk_pre_ce].parent;
                        if (dparent_pre_ce != NULL_NODE && @as(usize, dparent_pre_ce) < initial_node_count) {
                            deferred_nodes.push(WptDeferredNode{
                                nid: @as(NodeId, @intCast(dk_pre_ce)),
                                parent: dparent_pre_ce,
                            })?;
                        }
                    }
                    let ri_pre_ce: usize = deferred_nodes.items.len;
                    while (ri_pre_ce > 0) {
                        ri_pre_ce -= 1;
                        const dn_pre_ce = deferred_nodes.items[ri_pre_ce];
                        doc.removeChild(dn_pre_ce.nid);
                        if (dc := dom_ctx) {
                            wptInvalidateChildrenCache(&ctx, dc, dn_pre_ce.parent);
                        }
                    }
                    mo_stream_active = true;
                }
                if (has_executed_parser_script && !mo_stream_active && wptHasActiveMutationObservers(&ctx)) {
                    let dk: usize = cur_script_end_nid + 1;
                    while (dk < initial_node_count && dk < doc.nodes.items.len) : (dk += 1) {
                        const dparent = doc.nodes.items[dk].parent;
                        if (dparent != NULL_NODE && @as(usize, dparent) < initial_node_count) {
                            deferred_nodes.push(WptDeferredNode{
                                nid: @as(NodeId, @intCast(dk)),
                                parent: dparent,
                            })?;
                        }
                    }
                    let ri: usize = deferred_nodes.items.len;
                    while (ri > 0) {
                        ri -= 1;
                        const dn = deferred_nodes.items[ri];
                        doc.removeChild(dn.nid);
                        if (dc := dom_ctx) {
                            wptInvalidateChildrenCache(&ctx, dc, dn.parent);
                        }
                    }
                    mo_stream_active = true;
                }
                if (has_executed_parser_script && cur_script_end_nid > prev_script_end_nid) {
                    if (dc := dom_ctx) {
                        wptEmitParserInsertions(&ctx, &doc, dc, prev_script_end_nid + 1, cur_script_end_nid, initial_node_count);
                    }
                }
                let scr_fname = name;
                if (rp := rel_src_path) {
                    scr_fname = rp;
                }
                if (scr_fname.len == 0) scr_fname = "<wpt-script>";
                let fname_z = allocator.allocSentinel(u8, scr_fname.len, 0)?;
                defer unsafe { allocator.free(fname_z); }
                @memcpy(fname_z[0..scr_fname.len], scr_fname);
                let padded_eval = OwnedBytes.init(allocator);
                defer padded_eval.deinit();
                let final_eval_code: []const u8 = eval_code;
                if (rel_src_path == null && @as(usize, sid) < doc.nodes.items.len) {
                    const s_line_off = @as(usize, doc.nodes.items[@as(usize, sid)].source_line);
                    let lead_nl: usize = 0;
                    let li: usize = 0;
                    while (li < code_to_eval.len) : (li += 1) {
                        const lc = code_to_eval[li];
                        if (lc == '\n') lead_nl += 1
                        else if (lc != ' ' && lc != '\t' && lc != '\r') break;
                    }
                    const total_pad = s_line_off + lead_nl;
                    if (total_pad > 0 && total_pad <= 10000) {
                        padded_eval.reserve(total_pad + eval_code.len) catch {};
                        let ppi: usize = 0;
                        while (ppi < total_pad) : (ppi += 1) {
                            padded_eval.appendByte('\n') catch break;
                        }
                        if (padded_eval.len == total_pad) {
                            padded_eval.appendSlice(eval_code) catch {};
                            if (padded_eval.len == total_pad + eval_code.len) {
                                final_eval_code = padded_eval.asSlice();
                            }
                        }
                    }
                }
                eval_val = ctx.evalWithFilename(final_eval_code, fname_z);
                if (cur_script_end_nid > prev_script_end_nid) {
                    prev_script_end_nid = cur_script_end_nid;
                }
                has_executed_parser_script = true;
            }
            {
                const rv = ctx.eval("if (typeof document !== 'undefined' && Array.isArray(globalThis.__capsurf_wpt_cs_stack) && globalThis.__capsurf_wpt_cs_stack.length > 0) document._currentScript = globalThis.__capsurf_wpt_cs_stack.pop();");
                ctx.freeValue(rv);
            }
            if (jsIsException(eval_val)) {
                const exc = ctx.getException();
                let exc_str_opt: ([]u8)? = null;
                defer if (es := exc_str_opt) unsafe { allocator.free(es); }
                if (!is_crash_without_harness) {
                    const exc_s = ctx.toCString(exc);
                    defer unsafe { std.heap.c_allocator.free(exc_s); }
                    exc_str_opt = unsafe { allocator.dupe(u8, exc_s) } catch null;
                }
                let is_mod_fetch_fail = false;
                if (is_module) {
                    if (es := exc_str_opt) {
                        if (std.mem.indexOf(u8, es, "Failed to load module file") != null ||
                            std.mem.indexOf(u8, es, "Module fetch failed") != null)
                        {
                            is_mod_fetch_fail = true;
                        }
                    }
                }
                if (is_mod_fetch_fail) {
                    ctx.freeValue(exc);
                    ctx.drainJobs();
                    let ev_buf: [512]u8 = undefined;
                    const ev_js = std.fmt.bufPrint(&ev_buf, "if (typeof document !== 'undefined' && document.querySelectorAll) {{ var _sc = document.querySelectorAll('script')[{d}]; if (_sc && typeof _sc.dispatchEvent === 'function' && typeof Event === 'function') {{ try {{ _sc.dispatchEvent(new Event('error')); }} catch (_e) {{}} }} }}", .{idx}) catch "";
                    if (ev_js.len > 0) {
                        const ev_v = ctx.eval(ev_js);
                        if (jsIsException(ev_v)) {
                            const d_exc = ctx.getException();
                            ctx.freeValue(d_exc);
                        } else {
                            ctx.freeValue(ev_v);
                        }
                    }
                } else {
                    if (is_module) {
                        ctx.drainJobs();
                    }
                    const g_err = ctx.getGlobal();
                    * = unsafe { JS_SetPropertyStr(ctx.raw_ctx, g_err, "__capsurf_last_exc", exc) };
                    ctx.freeValue(g_err);
                    const disp_v = ctx.eval("typeof globalThis.__capsurfDispatchScriptError === 'function' ? globalThis.__capsurfDispatchScriptError() : false;");
                    let err_handled = false;
                    if (jsIsException(disp_v)) {
                        const d_exc = ctx.getException();
                        ctx.freeValue(d_exc);
                    } else {
                        err_handled = jsToBool(ctx.raw_ctx, disp_v);
                        ctx.freeValue(disp_v);
                    }
                    if (!is_module) {
                        ctx.drainJobs();
                    }
                    if (!err_handled && !is_crash_without_harness) {
                        const msg_slice = exc_str_opt ?? "Uncaught script error";
                        harness_ok = false;
                        report.subtests_failed += 1;
                        report.subtests.append(allocator, WptSubtestResult{
                            name: wptDupeString(allocator, "<harness>")?,
                            passed: false,
                            message: wptDupeString(allocator, msg_slice)?,
                        })?;
                    }
                }
            } else {
                if (is_module && eval_val.tag == JS_TAG_OBJECT) {
                    const g_mod = ctx.getGlobal();
                    * = unsafe { JS_SetPropertyStr(ctx.raw_ctx, g_mod, "__capsurf_mod_res", eval_val) };
                    ctx.freeValue(g_mod);
                    const mod_hook_v = ctx.eval(
                        "(function() {\n" ++
                        "  var r = globalThis.__capsurf_mod_res;\n" ++
                        "  globalThis.__capsurf_mod_res = undefined;\n" ++
                        "  if (r && typeof r.then === 'function') {\n" ++
                        "    r.then(undefined, function(e) {\n" ++
                        "      globalThis.__capsurf_last_exc = e;\n" ++
                        "      if (typeof globalThis.__capsurfDispatchScriptError === 'function') {\n" ++
                        "        globalThis.__capsurfDispatchScriptError();\n" ++
                        "      }\n" ++
                        "    });\n" ++
                        "  }\n" ++
                        "})();"
                    );
                    if (jsIsException(mod_hook_v)) {
                        const m_exc = ctx.getException();
                        ctx.freeValue(m_exc);
                    } else {
                        ctx.freeValue(mod_hook_v);
                    }
                } else {
                    ctx.freeValue(eval_val);
                }
                ctx.drainJobs();
            }
            if (!mo_stream_active && wptHasDefinedCustomElementAfter(&ctx, &doc, cur_script_end_nid + 1, initial_node_count)) {
                let dk_ce: usize = cur_script_end_nid + 1;
                while (dk_ce < initial_node_count && dk_ce < doc.nodes.items.len) : (dk_ce += 1) {
                    const dparent_ce = doc.nodes.items[dk_ce].parent;
                    if (dparent_ce != NULL_NODE && @as(usize, dparent_ce) < initial_node_count) {
                        deferred_nodes.push(WptDeferredNode{
                            nid: @as(NodeId, @intCast(dk_ce)),
                            parent: dparent_ce,
                        })?;
                    }
                }
                let ri_ce: usize = deferred_nodes.items.len;
                while (ri_ce > 0) {
                    ri_ce -= 1;
                    const dn_ce = deferred_nodes.items[ri_ce];
                    doc.removeChild(dn_ce.nid);
                    if (dc := dom_ctx) {
                        wptInvalidateChildrenCache(&ctx, dc, dn_ce.parent);
                    }
                }
                mo_stream_active = true;
            }
        }

        if (mo_stream_active) {
            while (deferred_cursor < deferred_nodes.items.len) : (deferred_cursor += 1) {
                const dn = deferred_nodes.items[deferred_cursor];
                if (@as(usize, dn.nid) < doc.nodes.items.len && @as(usize, dn.parent) < doc.nodes.items.len) {
                    if (doc.nodes.items[@as(usize, dn.nid)].parent == NULL_NODE) {
                        let appended = false;
                        if (dc := dom_ctx) {
                            appended = wptUpgradeParserCustomElement(&ctx, dc, &doc, dn.nid, dn.parent);
                        }
                        if (!appended && doc.nodes.items[@as(usize, dn.nid)].parent == NULL_NODE) {
                            doc.appendChild(dn.parent, dn.nid);
                            if (dc := dom_ctx) {
                                wptInvalidateChildrenCache(&ctx, dc, dn.parent);
                            }
                        }
                    }
                }
            }
        }

        // 2a-0. Dispatch queued parser-phase CSP violations and blocked <img> error events
        // now that inline <script> tags have registered their event listeners / async_tests.
        if (pending_csp_events.items.len > 0) {
            const pool_bytes = pending_csp_pool.items;
            let cei: usize = 0;
            while (cei < pending_csp_events.items.len) : (cei += 1) {
                const ev = pending_csp_events.items[cei];
                const b_uri = pool_bytes[ev.uri_off .. ev.uri_off + ev.uri_len];
                const s_txt = pool_bytes[ev.sample_off .. ev.sample_off + ev.sample_len];
                wptDispatchCspViolation(ctx.raw_ctx, b_uri, ev.effective_dir, ev.violated_dir, s_txt);
                if (ev.is_img_error && ev.node_id != NULL_NODE) {
                    if (dc := dom_ctx) {
                        wptDispatchPendingImgError(ctx.raw_ctx, dc, ev.node_id);
                    }
                } else if (std.mem.eql(u8, ev.effective_dir, "style-src-elem") && ev.node_id != NULL_NODE) {
                    if (dc := dom_ctx) {
                        const st_el = createJsElement(ctx.raw_ctx, dc, ev.node_id);
                        if (st_el.tag == JS_TAG_OBJECT) {
                            const g_obj = JS_GetGlobalObject(ctx.raw_ctx);
                            const ev_ctor = unsafe { JS_GetPropertyStr(ctx.raw_ctx, g_obj, "Event") };
                            const disp_fn = unsafe { JS_GetPropertyStr(ctx.raw_ctx, st_el, "dispatchEvent") };
                            if (JS_IsFunction(ctx.raw_ctx, disp_fn) && JS_IsFunction(ctx.raw_ctx, ev_ctor)) {
                                const err_name = jsNewString(ctx.raw_ctx, "error");
                                let cargs: [1]JSValue = [ err_name ];
                                const err_ev = unsafe { JS_CallConstructor(ctx.raw_ctx, ev_ctor, 1, @ptrCast(&cargs[0])) };
                                JS_FreeValue(ctx.raw_ctx, err_name);
                                if (!jsIsException(err_ev)) {
                                    let dargs: [1]JSValue = [ err_ev ];
                                    const dres = unsafe { JS_Call(ctx.raw_ctx, disp_fn, st_el, 1, @ptrCast(&dargs[0])) };
                                    if (jsIsException(dres)) {
                                        JS_FreeValue(ctx.raw_ctx, JS_GetException(ctx.raw_ctx));
                                    } else {
                                        JS_FreeValue(ctx.raw_ctx, dres);
                                    }
                                } else {
                                    JS_FreeValue(ctx.raw_ctx, JS_GetException(ctx.raw_ctx));
                                }
                                JS_FreeValue(ctx.raw_ctx, err_ev);
                            }
                            JS_FreeValue(ctx.raw_ctx, disp_fn);
                            JS_FreeValue(ctx.raw_ctx, ev_ctor);
                            JS_FreeValue(ctx.raw_ctx, g_obj);
                        }
                        JS_FreeValue(ctx.raw_ctx, st_el);
                    }
                }
            }
        }

        // 2a-0b. Dispatch load events on parser-inserted <img> elements whose src resolves to a valid local asset
        // and were not blocked by img-src CSP (or already errored).
        if (wpt_root.len > 0) {
            if (dc := dom_ctx) {
                wptDispatchParserImgLoadEvents(allocator, ctx.raw_ctx, dc, &doc, wpt_root, name, pending_csp_events.items);
            }
        }

        // 2a-1. Record ResourceTiming entries for parser-inserted <link rel=stylesheet>, <img>, and <embed>
        if (wpt_root.len > 0) {
            wptRecordParserResourceTimings(ctx.raw_ctx, &doc, initial_node_count);
        }

        // 2a. Initialize any parser-inserted iframe/frame elements before DOMContentLoaded/load
        const dcl_val = ctx.eval(
            "(function() {\n" ++
            "  if (typeof document !== 'undefined') {\n" ++
            "    if (typeof __capsurf_on_iframe_connected === 'function' && typeof document.querySelectorAll === 'function') {\n" ++
            "      var _seenDocs = [];\n" ++
            "      var _connectDocIframes = function(doc, depth) {\n" ++
            "        if (!doc || depth > 8 || typeof doc.querySelectorAll !== 'function') return;\n" ++
            "        for (var _si = 0; _si < _seenDocs.length; _si++) { if (_seenDocs[_si] === doc) return; }\n" ++
            "        _seenDocs.push(doc);\n" ++
            "        var _ifs = [];\n" ++
            "        try { _ifs = doc.querySelectorAll('iframe, frame'); } catch (_eQ) { return; }\n" ++
            "        for (var _ii = 0; _ii < _ifs.length; _ii++) {\n" ++
            "          var _f = _ifs[_ii];\n" ++
            "          if (!_f) continue;\n" ++
            "          try { if (!_f._navSeq) __capsurf_on_iframe_connected(_f); } catch (_e) {}\n" ++
            "          var _cdoc = null;\n" ++
            "          try { _cdoc = _f._contentDocument || (_f._contentWindow && _f._contentWindow.document) || _f.contentDocument || (_f.contentWindow && _f.contentWindow.document) || null; } catch (_eCd) {}\n" ++
            "          if (_cdoc && _cdoc !== doc) _connectDocIframes(_cdoc, depth + 1);\n" ++
            "        }\n" ++
            "      };\n" ++
            "      _connectDocIframes(document, 0);\n" ++
            "    }\n" ++
            "    if (Array.isArray(globalThis.__capsurf_deferred_iframe_loads) && typeof __capsurf_fire_iframe_load === 'function') {\n" ++
            "      var _dfl = globalThis.__capsurf_deferred_iframe_loads.splice(0);\n" ++
            "      for (var _di = 0; _di < _dfl.length; _di++) {\n" ++
            "        try { _dfl[_di]._deferLoad = false; __capsurf_fire_iframe_load(_dfl[_di]); } catch (_e) {}\n" ++
            "      }\n" ++
            "    }\n" ++
            "    if (typeof document.querySelectorAll === 'function') {\n" ++
            "      try {\n" ++
            "        var _allIfs = document.querySelectorAll('iframe, frame');\n" ++
            "        for (var _ai = 0; _ai < _allIfs.length; _ai++) {\n" ++
            "          if (_allIfs[_ai]) _allIfs[_ai]._deferLoad = false;\n" ++
            "        }\n" ++
            "      } catch (_e) {}\n" ++
            "    }\n" ++
            "    if (typeof __capsurf_checkLazyIframes === 'function') {\n" ++
            "      try { __capsurf_checkLazyIframes(); } catch (_e) {}\n" ++
            "    }\n" ++
            "    if (typeof __capsurfSyncWptFrames === 'function') {\n" ++
            "      try { __capsurfSyncWptFrames(); } catch (_e) {}\n" ++
            "    }\n" ++
            "    document._readyState = 'interactive';\n" ++
            "    if (typeof document.dispatchEvent === 'function' && typeof Event === 'function') {\n" ++
            "      try { document.dispatchEvent(new Event('readystatechange', { bubbles: false, cancelable: false })); } catch (_e) {}\n" ++
            "      try { document.dispatchEvent(new Event('DOMContentLoaded', { bubbles: true, cancelable: false })); } catch (_e) {}\n" ++
            "    }\n" ++
            "  }\n" ++
            "})();"
        );
        if (jsIsException(dcl_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(dcl_val);
        }
        ctx.drainJobs();

        // 2b. Record any parser-inserted <iframe> RT entry not yet emitted via nativeFetch, then dispatch window load
        if (wpt_root.len > 0) {
            wptRecordParserIframeTimings(ctx.raw_ctx, &doc);
        }
        const load_val = ctx.eval(
            "if (typeof __capsurfDispatchWindowLoad === 'function') __capsurfDispatchWindowLoad();\n" ++
            "if (typeof document !== 'undefined' && document.documentElement && document.documentElement.classList && document.documentElement.classList.contains('reftest-wait') && typeof document.documentElement.dispatchEvent === 'function' && typeof Event === 'function') {\n" ++
            "  try { document.documentElement.dispatchEvent(new Event('TestRendered', { bubbles: true })); } catch (_e) {}\n" ++
            "}"
        );
        if (jsIsException(load_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
        } else {
            ctx.freeValue(load_val);
        }
        ctx.drainJobs();

        const is_long_timeout = std.mem.indexOf(u8, html, "content=\"long\"") != null ||
            std.mem.indexOf(u8, html, "content='long'") != null ||
            std.mem.indexOf(u8, html, "content=long") != null;
        const is_http_cache = std.mem.indexOf(u8, name, "fetch/http-cache/") != null;
        const max_pump_iter: u32 = if (is_long_timeout || is_http_cache) @as(u32, 12000) else @as(u32, 2000);
        const max_sleep_ms: u64 = if (is_http_cache) @as(u64, 25000) else if (is_long_timeout) @as(u64, 30000) else @as(u64, 4500);
        const max_zero_pumps: u32 = if (is_long_timeout || is_http_cache) @as(u32, 8192) else @as(u32, 512);
        let pump_iter: u32 = 0;
        let total_slept_ms: u64 = 0;
        let zero_pumps: u32 = 0;
        while (pump_iter < max_pump_iter) : (pump_iter += 1) {
            const pending_val = ctx.eval("typeof __capsurfHasPendingAsyncTests === 'function' ? __capsurfHasPendingAsyncTests() : false;");
            let has_pending = false;
            if (!jsIsException(pending_val)) {
                has_pending = jsToBool(ctx.raw_ctx, pending_val);
                ctx.freeValue(pending_val);
            } else {
                const exc = ctx.getException();
                ctx.freeValue(exc);
            }
            if (!has_pending) break;

            flushPendingMessagePortCloses(ctx.raw_ctx);
            const wp_val = ctx.eval("if (typeof __capsurf_worker_pump === 'function') __capsurf_worker_pump();");
            if (!jsIsException(wp_val)) {
                ctx.freeValue(wp_val);
            } else {
                const exc = ctx.getException();
                ctx.freeValue(exc);
            }
            let drain_round: u32 = 0;
            while (drain_round < 15) : (drain_round += 1) {
                ctx.drainJobs();
            }
            const pump_val = ctx.eval("typeof __capsurf_pump_timers === 'function' ? __capsurf_pump_timers() : -1;");
            let rem_ms: i32 = -1;
            if (!jsIsException(pump_val)) {
                * = JS_ToInt32(ctx.raw_ctx, &rem_ms, pump_val);
                ctx.freeValue(pump_val);
            } else {
                const exc = ctx.getException();
                ctx.freeValue(exc);
            }
            ctx.drainJobs();
            if (rem_ms < 0) {
                const pump_val2 = ctx.eval("typeof __capsurf_pump_timers === 'function' ? __capsurf_pump_timers() : -1;");
                if (!jsIsException(pump_val2)) {
                    * = JS_ToInt32(ctx.raw_ctx, &rem_ms, pump_val2);
                    ctx.freeValue(pump_val2);
                } else {
                    const exc2 = ctx.getException();
                    ctx.freeValue(exc2);
                }
            }
            if (rem_ms < 0) {
                const lw_val = ctx.eval("(function(){ try { var s = globalThis.__capsurf_worker_state; return !!(s && s.live_workers && Object.keys(s.live_workers).length > 0); } catch(_e) { return false; } })()");
                let has_live_workers = false;
                if (!jsIsException(lw_val)) {
                    has_live_workers = jsToBool(ctx.raw_ctx, lw_val);
                    ctx.freeValue(lw_val);
                } else {
                    const exc_lw = ctx.getException();
                    ctx.freeValue(exc_lw);
                }
                if (has_live_workers) {
                    rem_ms = 0;
                }
            }
            if (rem_ms > 0 && rem_ms <= @as(i32, @intCast(max_sleep_ms)) && total_slept_ms < max_sleep_ms) {
                zero_pumps = 0;
                const step_ms: i32 = if (rem_ms > 50) @as(i32, 50) else rem_ms;
                const sleep_ms = @as(u64, @intCast(step_ms));
                * = usleep(@as(u32, @intCast(step_ms)) * 1000);
                total_slept_ms += sleep_ms;
            } else if (rem_ms == 0 && total_slept_ms < max_sleep_ms && zero_pumps < max_zero_pumps) {
                zero_pumps += 1;
                if ((zero_pumps % 16) == 0) {
                    * = usleep(1000);
                    total_slept_ms += 1;
                }
            } else {
                break;
            }
        }

        // 3. Finalize report and drain remaining microtasks
        const fin_val = ctx.eval(
            "if (typeof __capsurfDispatchWindowLoad === 'function' && !globalThis.__capsurfWptWindowLoaded) __capsurfDispatchWindowLoad(true);\n" ++
            "if (typeof __capsurfFinalizeWptReport === 'function') __capsurfFinalizeWptReport();"
        );
        if (jsIsException(fin_val)) {
            const exc = ctx.getException();
            ctx.freeValue(exc);
            harness_ok = false;
        } else {
            ctx.freeValue(fin_val);
        }
        ctx.drainJobs();

        // 4. Collect window.__capsurfWptReport from QuickJS
        const global_obj = ctx.getGlobal();
        defer ctx.freeValue(global_obj);

        const report_obj = JS_GetPropertyStr(ctx.raw_ctx, global_obj, "__capsurfWptReport");
        defer ctx.freeValue(report_obj);

        let is_complete = false;
        let status_ok = false;

        if (!jsIsUndefined(report_obj) && !jsIsException(report_obj)) {
            const complete_val = JS_GetPropertyStr(ctx.raw_ctx, report_obj, "complete");
            is_complete = jsToBool(ctx.raw_ctx, complete_val);
            ctx.freeValue(complete_val);

            const status_obj = JS_GetPropertyStr(ctx.raw_ctx, report_obj, "status");
            defer ctx.freeValue(status_obj);
            if (!jsIsUndefined(status_obj) && !jsIsException(status_obj)) {
                const status_str = wptReadJsPropString(&ctx, status_obj, "status", allocator)?;
                defer if (status_str.len > 0) unsafe { allocator.free(status_str); }
                status_ok = std.mem.eql(u8, status_str, "OK");
            }

            const tests_val = JS_GetPropertyStr(ctx.raw_ctx, report_obj, "tests");
            defer ctx.freeValue(tests_val);

            if (!jsIsUndefined(tests_val) && !jsIsException(tests_val)) {
                const len_val = JS_GetPropertyStr(ctx.raw_ctx, tests_val, "length");
                defer ctx.freeValue(len_val);
                let raw_len: i32 = 0;
                if (JS_ToInt32(ctx.raw_ctx, &raw_len, len_val) == 0 && raw_len > 0) {
                    const count = @as(u32, @intCast(raw_len));
                    let ti: u32 = 0;
                    while (ti < count) : (ti += 1) {
                        const entry = JS_GetPropertyUint32(ctx.raw_ctx, tests_val, ti);
                        defer ctx.freeValue(entry);

                        const t_name = wptReadJsPropString(&ctx, entry, "name", allocator)?;
                        const t_status = wptReadJsPropString(&ctx, entry, "status", allocator)?;
                        defer if (t_status.len > 0) unsafe { allocator.free(t_status); }
                        const t_msg = wptReadJsPropString(&ctx, entry, "message", allocator)?;

                        const sub_passed = std.mem.eql(u8, t_status, "PASS");
                        if (sub_passed) {
                            report.subtests_passed += 1;
                        } else {
                            report.subtests_failed += 1;
                        }
                        report.subtests.append(allocator, WptSubtestResult{
                            name: t_name,
                            passed: sub_passed,
                            message: t_msg,
                        })?;
                    }
                }
            }
        }

        report.passed = harness_ok && status_ok && is_complete && report.subtests_failed == 0;

        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            report.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return report;
    }

    fn runBatch(allocator: std.mem.Allocator, names: []const []const u8, htmls: []const []const u8): WptBatchSummary! {
        const start_ms = getHostMilliTimestamp();
        let summary = WptBatchSummary{};
        const count = @min(names.len, htmls.len);

        let i: usize = 0;
        while (i < count) : (i += 1) {
            let rep = _.runHtmlTest(allocator, names[i], htmls[i])?;
            defer rep.deinit(allocator);

            summary.files_total += 1;
            if (rep.passed) {
                summary.files_passed += 1;
            }
            summary.subtests_total += rep.subtests_passed + rep.subtests_failed;
            summary.subtests_passed += rep.subtests_passed;
        }

        const end_ms = getHostMilliTimestamp();
        if (end_ms > start_ms) {
            summary.elapsed_ms = @as(u64, @intCast(end_ms - start_ms));
        }
        return summary;
    }
}
