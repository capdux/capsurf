// test/unit/js/test_native_webapis.cp
// Whitebox unit tests for QuickJS Native WebAPI Bridge (src/js/native_webapis.cp):
// URLPattern, cap:url parseDataUrl, isSameSite, and registrableDomain.

import { test, expect_eq } from "cap:test";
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
}
