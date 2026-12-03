// src/js/native_webapis.cp
// CapSurf QuickJS Native WebAPI Bridge
// Exposes pure-CP WHATWG URLPattern and cap:url (RFC 2397 Data URL, PSL site boundary)
// directly onto QuickJS globalThis.

import { URLPattern } from "urlpattern";
import { parseDataUrl, isSameSite, registrableDomain } from "cap:url";
import {
    JSContext,
    JSValue,
    JsContext,
    jsNull,
    jsFalse,
    jsBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
    jsNewString,
    defineMethod,
    JS_GetGlobalObject,
    JS_FreeValue,
    JS_ToCStringLen2,
    JS_FreeCString,
} from "./qjs_engine.cp";

@c fn nwaUrlPatternTest(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();

    const pat_val = unsafe { argv[0] };
    const inp_val = unsafe { argv[1] };

    let pat_len: usize = 0;
    const pat_ptr = JS_ToCStringLen2(ctx, &pat_len, pat_val, 0);
    if (pat_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, pat_ptr);

    let inp_len: usize = 0;
    const inp_ptr = JS_ToCStringLen2(ctx, &inp_len, inp_val, 0);
    if (inp_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, inp_ptr);

    let pat_base_ptr: [*]const u8!? = null;
    let pat_base_len: usize = 0;
    if (argc >= 3) {
        const pb_val = unsafe { argv[2] };
        if (!jsIsUndefined(pb_val) && !jsIsNull(pb_val)) {
            pat_base_ptr = JS_ToCStringLen2(ctx, &pat_base_len, pb_val, 0);
        }
    }
    defer if (pat_base_ptr != null) JS_FreeCString(ctx, pat_base_ptr);

    let inp_base_ptr: [*]const u8!? = null;
    let inp_base_len: usize = 0;
    if (argc >= 4) {
        const ib_val = unsafe { argv[3] };
        if (!jsIsUndefined(ib_val) && !jsIsNull(ib_val)) {
            inp_base_ptr = JS_ToCStringLen2(ctx, &inp_base_len, ib_val, 0);
        }
    }
    defer if (inp_base_ptr != null) JS_FreeCString(ctx, inp_base_ptr);

    const pat_slice: []const u8 = unsafe { pat_ptr.?[0..pat_len] };
    const inp_slice: []const u8 = unsafe { inp_ptr.?[0..inp_len] };

    let pat_base: string? = null;
    if (pat_base_ptr != null) {
        pat_base = unsafe { pat_base_ptr.?[0..pat_base_len] };
    }
    let inp_base: string? = null;
    if (inp_base_ptr != null) {
        inp_base = unsafe { inp_base_ptr.?[0..inp_base_len] };
    }

    if (pat := URLPattern.fromString(pat_slice, pat_base)) {
        return jsBool(pat.testUrl(inp_slice, inp_base));
    }
    return jsFalse();
}

@c fn nwaParseDataUrl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    const url_val = unsafe { argv[0] };
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, url_val, 0);
    if (url_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, url_ptr);

    const url_slice: []const u8 = unsafe { url_ptr.?[0..url_len] };
    if (du := parseDataUrl(url_slice)) {
        const essence = du.essence();
        let stack_decode: [8192]u8 = [0; 8192];
        let heap_decode: ([]u8)? = null;
        defer if (heap_decode != null) std.heap.page_allocator.free(heap_decode.?);

        let decode_buf: []u8 = stack_decode[0..];
        if (du.data.len > stack_decode.len) {
            const alloc_buf = std.heap.page_allocator.alloc(u8, du.data.len + 16) catch return jsNull();
            heap_decode = alloc_buf;
            decode_buf = alloc_buf;
        }

        if (decoded := du.decodePayload(decode_buf)) {
            const total_len = essence.len + 1 + decoded.len;
            let stack_out: [8448]u8 = [0; 8448];
            if (total_len <= stack_out.len) {
                @memcpy(stack_out[0..essence.len], essence);
                stack_out[essence.len] = '|';
                @memcpy(stack_out[essence.len + 1 .. total_len], decoded);
                return jsNewString(ctx, stack_out[0..total_len]);
            }
            let heap_out = std.heap.page_allocator.alloc(u8, total_len) catch return jsNull();
            defer std.heap.page_allocator.free(heap_out);
            @memcpy(heap_out[0..essence.len], essence);
            heap_out[essence.len] = '|';
            @memcpy(heap_out[essence.len + 1 .. total_len], decoded);
            return jsNewString(ctx, heap_out);
        }
    }
    return jsNull();
}

@c fn nwaIsSameSite(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();

    const a_val = unsafe { argv[0] };
    const b_val = unsafe { argv[1] };

    let a_len: usize = 0;
    const a_ptr = JS_ToCStringLen2(ctx, &a_len, a_val, 0);
    if (a_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, a_ptr);

    let b_len: usize = 0;
    const b_ptr = JS_ToCStringLen2(ctx, &b_len, b_val, 0);
    if (b_ptr == null) return jsFalse();
    defer JS_FreeCString(ctx, b_ptr);

    const a_slice: []const u8 = unsafe { a_ptr.?[0..a_len] };
    const b_slice: []const u8 = unsafe { b_ptr.?[0..b_len] };
    return jsBool(isSameSite(a_slice, b_slice));
}

@c fn nwaRegistrableDomain(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();

    const host_val = unsafe { argv[0] };
    let host_len: usize = 0;
    const host_ptr = JS_ToCStringLen2(ctx, &host_len, host_val, 0);
    if (host_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, host_ptr);

    const host_slice: []const u8 = unsafe { host_ptr.?[0..host_len] };
    if (rd := registrableDomain(host_slice)) {
        return jsNewString(ctx, rd);
    }
    return jsNull();
}

const URLPATTERN_WRAPPER_JS: []const u8 =
    "(function(){if(typeof globalThis.URLPattern==='undefined'){globalThis.URLPattern=class URLPattern{constructor(pattern,baseURL){this._pattern=typeof pattern==='string'?pattern:String(pattern);this._baseURL=baseURL;}test(input,baseURL){return __capsurf_urlpattern_test(this._pattern,String(input),this._baseURL,baseURL);}};}})();";

/// Mount native WebAPI bridges (`URLPattern`, `parseDataUrl`, `isSameSite`, `registrableDomain`)
/// onto the QuickJS global object.
pub fn mountNativeWebApis(ctx: *JsContext)! {
    const raw = ctx.raw_ctx;
    const global = JS_GetGlobalObject(raw);
    defer JS_FreeValue(raw, global);

    defineMethod(raw, global, "__capsurf_urlpattern_test", nwaUrlPatternTest, 2);
    defineMethod(raw, global, "__capsurf_parse_data_url", nwaParseDataUrl, 1);
    defineMethod(raw, global, "__capsurf_is_same_site", nwaIsSameSite, 2);
    defineMethod(raw, global, "__capsurf_registrable_domain", nwaRegistrableDomain, 1);

    const res = ctx.evalWithFilename(URLPATTERN_WRAPPER_JS, "<native_webapis>");
    defer ctx.freeValue(res);
    if (jsIsException(res)) {
        return error.NativeWebApiMountFailed;
    }
}
