import { chromium, Browser, Page, Response, NameValue, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

const _keep_nv = @sizeOf(NameValue);

fn checkHeadersArray(resp: Response, alloc: std.mem.Allocator): bool {
    const arr = resp.headersArray(alloc) catch return false;
    defer alloc.free(arr);
    return arr.len == 2;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_network_response] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_network_response] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_network_response] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let json_buf: [128]u8 = undefined;
    const json_url = std.fmt.bufPrint(&json_buf, "http://127.0.0.1:{d}/simple.json", .{http_port}) catch return false;
    let err404_buf: [128]u8 = undefined;
    const err404_url = std.fmt.bufPrint(&err404_buf, "http://127.0.0.1:{d}/status/404", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_network_response] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_network_response] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. page.goto returns 200 OK response
    {
        const resp = page.goto(empty_url, GotoOptions{}) catch Response{ status: -1, status_text: "", ok: false };
        const ok = resp.status == 200 &&
            resp.isOk() &&
            std.mem.eql(u8, resp.statusText(), "OK") &&
            std.mem.indexOf(u8, resp.url, "/empty.html") != null;
        checkCase(&passed, &failed, "1. page.goto returns 200 OK response", ok);
    }

    // 2. Response struct status/statusText/isOk (200 vs 404)
    {
        const r200 = Response{ status: 200, status_text: "cool!", ok: true };
        const r404 = Response{ status: 404, status_text: "Not Found", ok: false };
        const ok = r200.isOk() &&
            std.mem.eql(u8, r200.statusText(), "cool!") &&
            !r404.isOk() &&
            r404.status == 404 &&
            std.mem.eql(u8, r404.statusText(), "Not Found");
        checkCase(&passed, &failed, "2. Response struct status/statusText/isOk", ok);
    }

    // 3. Response struct headers/allHeaders/headerValue/headersArray
    {
        const resp = Response{
            headers_json: "{\"foo\":\"bar\",\"baz\":\"bAz\"}",
        };
        const h1 = if (v := resp.headerValue("foo")) std.mem.eql(u8, v, "bar") else false;
        const h2 = if (v := resp.headerValue("BaZ")) std.mem.eql(u8, v, "bAz") else false;
        const h3 = resp.headerValue("missing") == null;
        const arr_ok = checkHeadersArray(resp, alloc);
        checkCase(&passed, &failed, "3. Response struct headers/headerValue/headersArray", h1 && h2 && h3 && arr_ok);
    }

    // 4. Response struct text/json/body
    {
        const resp = Response{
            body_bytes: "{\"foo\": \"bar\"}\n",
        };
        const txt_ok = std.mem.eql(u8, resp.text(), "{\"foo\": \"bar\"}\n");
        const body_ok = std.mem.eql(u8, resp.body(), "{\"foo\": \"bar\"}\n");
        const j = resp.json() catch "";
        const json_ok = std.mem.indexOf(u8, j, "\"foo\"") != null;
        checkCase(&passed, &failed, "4. Response struct text/json/body", txt_ok && body_ok && json_ok);
    }

    // 5. live page.goto('/status/404') returns actual HTTP 404 status
    {
        const resp = page.goto(err404_url, GotoOptions{}) catch Response{ status: -1, status_text: "", ok: false };
        const ok = resp.status == 404 && !resp.isOk();
        checkCase(&passed, &failed, "5. live page.goto('/status/404') reports status 404", ok);
    }

    // 6. live page.goto('/simple.json') populates response.text()/json()/headers
    {
        const resp = page.goto(json_url, GotoOptions{}) catch Response{ status: -1, status_text: "", ok: false };
        const has_txt = std.mem.indexOf(u8, resp.text(), "\"foo\"") != null;
        const has_ct = resp.headerValue("content-type") != null;
        checkCase(&passed, &failed, "6. live page.goto('/simple.json') populates text & headers", has_txt && has_ct);
    }

    // 7. live page.waitForResponse after fetch (Network.responseReceived wiring)
    {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.evaluate("fetch('/simple.json')") catch {};
        const resp = page.waitForResponse("**/simple.json", 500) catch Response{ status: -1, status_text: "", ok: false };
        const ok = resp.status == 200;
        checkCase(&passed, &failed, "7. live page.waitForResponse after fetch", ok);
    }

    std.debug.print("[page_network_response] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
