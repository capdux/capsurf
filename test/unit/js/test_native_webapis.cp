// test/unit/js/test_native_webapis.cp
// Whitebox unit tests for QuickJS Native WebAPI Bridge (src/js/native_webapis.cp):
// URLPattern, cap:url parseDataUrl, isSameSite, and registrableDomain.

import { test, expect_eq } from "cap:test";
import { exists, remove } from "cap:fs";
import {
    JsRuntime,
    JsContext,
    JSValue,
    jsIsException,
    jsIsNull,
    jsToBool,
} from "../../../src/js/qjs_engine.cp";
import { mountNativeWebApis } from "../../../src/js/native_webapis.cp";

fn main() {
    test("1. URLPattern class & __capsurf_urlpattern_test", () => {
        let rt = JsRuntime.init(2 * 1024 * 1024, 100000) catch unreachable;
        defer rt.deinit();

        let ctx = rt.createContext() catch unreachable;
        defer ctx.deinit();

        mountNativeWebApis(*ctx) catch unreachable;

        const v_match = ctx.eval("new URLPattern('https://*.example.com/books/:id').test('https://api.example.com/books/42')");
        defer ctx.freeValue(v_match);
        expect_eq(jsIsException(v_match), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_match), true);

        const v_nomatch = ctx.eval("new URLPattern('https://*.example.com/books/:id').test('https://other.org/books/42')");
        defer ctx.freeValue(v_nomatch);
        expect_eq(jsIsException(v_nomatch), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_nomatch), false);

        const v_direct = ctx.eval("__capsurf_urlpattern_test('https://example.com/items/:slug', 'https://example.com/items/abc')");
        defer ctx.freeValue(v_direct);
        expect_eq(jsIsException(v_direct), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_direct), true);
    });

    test("2. __capsurf_is_same_site & __capsurf_registrable_domain", () => {
        let rt = JsRuntime.init(2 * 1024 * 1024, 100000) catch unreachable;
        defer rt.deinit();

        let ctx = rt.createContext() catch unreachable;
        defer ctx.deinit();

        mountNativeWebApis(*ctx) catch unreachable;

        const v_same = ctx.eval("__capsurf_is_same_site('https://a.example.co.uk/1', 'https://b.example.co.uk/2')");
        defer ctx.freeValue(v_same);
        expect_eq(jsIsException(v_same), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_same), true);

        const v_diff = ctx.eval("__capsurf_is_same_site('https://a.example.co.uk/1', 'https://b.other.co.uk/2')");
        defer ctx.freeValue(v_diff);
        expect_eq(jsIsException(v_diff), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_diff), false);

        const v_rd = ctx.eval("__capsurf_registrable_domain('www.bbc.co.uk')");
        defer ctx.freeValue(v_rd);
        expect_eq(jsIsException(v_rd), false);
        expect_eq(jsIsNull(v_rd), false);
        const rd_str = ctx.toCString(v_rd);
        defer std.heap.page_allocator.free(rd_str);
        expect_eq(std.mem.eql(u8, rd_str, "bbc.co.uk"), true);

        const v_rd_null = ctx.eval("__capsurf_registrable_domain('localhost')");
        defer ctx.freeValue(v_rd_null);
        expect_eq(jsIsException(v_rd_null), false);
        expect_eq(jsIsNull(v_rd_null), true);
    });

    test("3. __capsurf_parse_data_url", () => {
        let rt = JsRuntime.init(2 * 1024 * 1024, 100000) catch unreachable;
        defer rt.deinit();

        let ctx = rt.createContext() catch unreachable;
        defer ctx.deinit();

        mountNativeWebApis(*ctx) catch unreachable;

        const v_html = ctx.eval("__capsurf_parse_data_url('data:text/html;charset=utf-8,<h1>Hi</h1>')");
        defer ctx.freeValue(v_html);
        expect_eq(jsIsException(v_html), false);
        expect_eq(jsIsNull(v_html), false);
        const html_str = ctx.toCString(v_html);
        defer std.heap.page_allocator.free(html_str);
        expect_eq(std.mem.eql(u8, html_str, "text/html|<h1>Hi</h1>"), true);

        const v_b64 = ctx.eval("__capsurf_parse_data_url('data:text/plain;base64,SGVsbG8=')");
        defer ctx.freeValue(v_b64);
        expect_eq(jsIsException(v_b64), false);
        expect_eq(jsIsNull(v_b64), false);
        const b64_str = ctx.toCString(v_b64);
        defer std.heap.page_allocator.free(b64_str);
        expect_eq(std.mem.eql(u8, b64_str, "text/plain|Hello"), true);

        const v_bad = ctx.eval("__capsurf_parse_data_url('https://example.com')");
        defer ctx.freeValue(v_bad);
        expect_eq(jsIsException(v_bad), false);
        expect_eq(jsIsNull(v_bad), true);
    });

    test("4. __capsurf_structured_clone_str (official structured-clone)", () => {
        let rt = JsRuntime.init(2 * 1024 * 1024, 100000) catch unreachable;
        defer rt.deinit();

        let ctx = rt.createContext() catch unreachable;
        defer ctx.deinit();

        mountNativeWebApis(*ctx) catch unreachable;

        const v_ok = ctx.eval("__capsurf_structured_clone_str('Hello CapSurf 世界 🚀')");
        defer ctx.freeValue(v_ok);
        expect_eq(jsIsException(v_ok), false);
        expect_eq(jsIsNull(v_ok), false);
        const s_ok = ctx.toCString(v_ok);
        defer std.heap.page_allocator.free(s_ok);
        expect_eq(std.mem.eql(u8, s_ok, "Hello CapSurf 世界 🚀"), true);

        const v_empty = ctx.eval("__capsurf_structured_clone_str('')");
        defer ctx.freeValue(v_empty);
        expect_eq(jsIsException(v_empty), false);
        expect_eq(jsIsNull(v_empty), false);
        const s_empty = ctx.toCString(v_empty);
        defer std.heap.page_allocator.free(s_empty);
        expect_eq(std.mem.eql(u8, s_empty, ""), true);
    });

    test("5. __capsurf_opfs_write & __capsurf_opfs_read (official opfs)", () => {
        let rt = JsRuntime.init(2 * 1024 * 1024, 100000) catch unreachable;
        defer rt.deinit();

        let ctx = rt.createContext() catch unreachable;
        defer ctx.deinit();

        mountNativeWebApis(*ctx) catch unreachable;

        const v_w = ctx.eval("__capsurf_opfs_write('https://app.example.com', 'docs/hello.txt', 'OPFS native payload!')");
        defer ctx.freeValue(v_w);
        expect_eq(jsIsException(v_w), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_w), true);

        const v_r = ctx.eval("__capsurf_opfs_read('https://app.example.com', 'docs/hello.txt')");
        defer ctx.freeValue(v_r);
        expect_eq(jsIsException(v_r), false);
        expect_eq(jsIsNull(v_r), false);
        const r_str = ctx.toCString(v_r);
        defer std.heap.page_allocator.free(r_str);
        expect_eq(std.mem.eql(u8, r_str, "OPFS native payload!"), true);

        // Origin isolation: another origin cannot read app.example.com's file
        const v_iso = ctx.eval("__capsurf_opfs_read('https://other.example.com', 'docs/hello.txt')");
        defer ctx.freeValue(v_iso);
        expect_eq(jsIsException(v_iso), false);
        expect_eq(jsIsNull(v_iso), true);

        // Path traversal defense: '..' segment must be rejected
        const v_trav = ctx.eval("__capsurf_opfs_write('https://app.example.com', '../escape.txt', 'nope')");
        defer ctx.freeValue(v_trav);
        expect_eq(jsIsException(v_trav), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_trav), false);
    });

    test("6. __capsurf_idb_encode_key, __capsurf_idb_put & __capsurf_idb_get (official indexeddb)", () => {
        if (exists("/tmp/capsurf_idb_native_unit_db.sqlite")) remove("/tmp/capsurf_idb_native_unit_db.sqlite");
        if (exists("/tmp/capsurf_idb_native_unit_db.sqlite-wal")) remove("/tmp/capsurf_idb_native_unit_db.sqlite-wal");
        if (exists("/tmp/capsurf_idb_native_unit_db.sqlite-shm")) remove("/tmp/capsurf_idb_native_unit_db.sqlite-shm");
        defer {
            if (exists("/tmp/capsurf_idb_native_unit_db.sqlite")) remove("/tmp/capsurf_idb_native_unit_db.sqlite");
            if (exists("/tmp/capsurf_idb_native_unit_db.sqlite-wal")) remove("/tmp/capsurf_idb_native_unit_db.sqlite-wal");
            if (exists("/tmp/capsurf_idb_native_unit_db.sqlite-shm")) remove("/tmp/capsurf_idb_native_unit_db.sqlite-shm");
        }

        let rt = JsRuntime.init(2 * 1024 * 1024, 100000) catch unreachable;
        defer rt.deinit();

        let ctx = rt.createContext() catch unreachable;
        defer ctx.deinit();

        mountNativeWebApis(*ctx) catch unreachable;

        // Order-preserving key encoding: "a" < "b" in hex lexicographical order
        const v_cmp = ctx.eval("__capsurf_idb_encode_key('a') < __capsurf_idb_encode_key('b') && __capsurf_idb_encode_key('a').length > 2");
        defer ctx.freeValue(v_cmp);
        expect_eq(jsIsException(v_cmp), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_cmp), true);

        const v_put = ctx.eval("__capsurf_idb_put('unit_db', 'user:1', '{\"name\":\"Ada\"}')");
        defer ctx.freeValue(v_put);
        expect_eq(jsIsException(v_put), false);
        expect_eq(jsToBool(ctx.raw_ctx, v_put), true);

        const v_get = ctx.eval("__capsurf_idb_get('unit_db', 'user:1')");
        defer ctx.freeValue(v_get);
        expect_eq(jsIsException(v_get), false);
        expect_eq(jsIsNull(v_get), false);
        const g_str = ctx.toCString(v_get);
        defer std.heap.page_allocator.free(g_str);
        expect_eq(std.mem.eql(u8, g_str, "{\"name\":\"Ada\"}"), true);

        const v_miss = ctx.eval("__capsurf_idb_get('unit_db', 'missing_key')");
        defer ctx.freeValue(v_miss);
        expect_eq(jsIsException(v_miss), false);
        expect_eq(jsIsNull(v_miss), true);
    });

    test("7. __capsurf_stream_roundtrip (official web-streams)", () => {
        let rt = JsRuntime.init(2 * 1024 * 1024, 100000) catch unreachable;
        defer rt.deinit();

        let ctx = rt.createContext() catch unreachable;
        defer ctx.deinit();

        mountNativeWebApis(*ctx) catch unreachable;

        const v_rt = ctx.eval("__capsurf_stream_roundtrip('Readable -> Transform -> Writable!')");
        defer ctx.freeValue(v_rt);
        expect_eq(jsIsException(v_rt), false);
        expect_eq(jsIsNull(v_rt), false);
        const rt_str = ctx.toCString(v_rt);
        defer std.heap.page_allocator.free(rt_str);
        expect_eq(std.mem.eql(u8, rt_str, "Readable -> Transform -> Writable!"), true);
    });
}
