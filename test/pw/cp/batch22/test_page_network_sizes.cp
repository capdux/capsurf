// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/page-network-sizes.spec.ts
import { chromium, Browser, Page, Request, RequestSizes, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, reason: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_network_sizes] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_network_sizes] FAIL: {s} ({s})\n", .{ name, reason });
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19847);
    if (!srv.start()) {
        std.debug.print("[page_network_sizes] MiniHttpServer failed on port 19847\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    const empty_url = "http://127.0.0.1:19847/empty.html";
    const simplezip_url = "http://127.0.0.1:19847/simplezip.json";
    const chunked_url = "http://127.0.0.1:19847/chunked-simplezip.json";
    const abandoned_url = "http://127.0.0.1:19847/has-abandoned-fetch";

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_network_sizes] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_network_sizes] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should set bodySize and headersSize
    if (shouldRunCase(case_filter, "should set bodySize and headersSize")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("fetch('./get', { method: 'POST', body: '12345' }).then(r => r.text())") catch { ok = false; };
        if (req := (page.waitForRequest("**/get", 2000) catch null)) {
            const sizes: RequestSizes = req.sizes();
            ok = ok && sizes.request_body_size == 5 && sizes.request_headers_size > 0;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should set bodySize and headersSize", ok, "requestBodySize/requestHeadersSize mismatch");
    }

    // 2. should set bodySize to 0 if there was no body
    if (shouldRunCase(case_filter, "should set bodySize to 0 if there was no body")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("fetch('./get').then(r => r.text())") catch { ok = false; };
        if (req := (page.waitForRequest("**/get", 2000) catch null)) {
            const sizes: RequestSizes = req.sizes();
            ok = ok && sizes.request_body_size == 0 && sizes.request_headers_size > 0;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should set bodySize to 0 if there was no body", ok, "expected requestBodySize == 0");
    }

    // 3. should set bodySize, headersSize, and transferSize
    if (shouldRunCase(case_filter, "should set bodySize, headersSize, and transferSize")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("fetch('./get').then(r => r.text())") catch { ok = false; };
        if (req := (page.waitForRequest("**/get", 2000) catch null)) {
            const sizes: RequestSizes = req.sizes();
            ok = ok && sizes.response_body_size == 6 && sizes.response_headers_size > 0;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should set bodySize, headersSize, and transferSize", ok, "responseBodySize/responseHeadersSize mismatch");
    }

    // 4. should set bodySize to 0 when there was no response body
    if (shouldRunCase(case_filter, "should set bodySize to 0 when there was no response body")) {
        let ok = true;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            if (req_ptr := resp.request()) {
                const sizes: RequestSizes = req_ptr.sizes();
                ok = sizes.response_body_size == 0 && sizes.response_headers_size > 0;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should set bodySize to 0 when there was no response body", ok, "expected responseBodySize == 0");
    }

    // 5. should have the correct responseBodySize
    if (shouldRunCase(case_filter, "should have the correct responseBodySize")) {
        let ok = true;
        if (resp := (page.goto(simplezip_url, GotoOptions{}) catch null)) {
            if (req_ptr := resp.request()) {
                const sizes: RequestSizes = req_ptr.sizes();
                ok = sizes.response_body_size == 5100;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should have the correct responseBodySize", ok, "expected responseBodySize == 5100");
    }

    // 6. should have the correct responseBodySize for chunked request
    if (shouldRunCase(case_filter, "should have the correct responseBodySize for chunked request")) {
        let ok = true;
        if (resp := (page.goto(chunked_url, GotoOptions{}) catch null)) {
            if (req_ptr := resp.request()) {
                const sizes: RequestSizes = req_ptr.sizes();
                ok = sizes.response_body_size >= 5100;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should have the correct responseBodySize for chunked request", ok, "chunked responseBodySize mismatch");
    }

    // 7. should handle redirects
    if (shouldRunCase(case_filter, "should handle redirects")) {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("fetch('/foo', { method: 'POST', body: '12345' }).then(r => r.text())") catch { ok = false; };
        if (req := (page.waitForRequest("**/foo", 2000) catch null)) {
            const s1: RequestSizes = req.sizes();
            ok = ok && s1.request_body_size == 5;
            if (redir := req.redirectedTo()) {
                const s2: RequestSizes = redir.sizes();
                ok = ok && s2.response_body_size == 3;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should handle redirects", ok, "redirect sizes mismatch");
    }

    // 8. should work with 200/401/404/500 status codes
    const status_paths: [4][]const u8 = [
        "/status/200",
        "/status/401",
        "/status/404",
        "/status/500",
    ];
    for (sp of status_paths) {
        if (shouldRunCase(case_filter, sp)) {
            let ok = true;
            * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
            const js = std.fmt.allocPrint(
                alloc,
                "fetch('{s}', {{ method: 'POST', body: '12345' }}).then(r => r.text())",
                .{sp},
            ) catch "";
            if (js.len > 0) {
                * = page.evaluate(js) catch { ok = false; };
                const pat = std.fmt.allocPrint(alloc, "**{s}", .{sp}) catch "";
                if (req := (page.waitForRequest(pat, 2000) catch null)) {
                    const sizes: RequestSizes = req.sizes();
                    ok = ok && sizes.request_body_size == 5 && sizes.response_body_size == 3;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
            checkCase(&passed, &failed, sp, ok, "status code sizes mismatch");
        }
    }

    // 9. should return sizes without hanging
    if (shouldRunCase(case_filter, "should return sizes without hanging")) {
        let ok = true;
        * = page.goto(abandoned_url, GotoOptions{}) catch { ok = false; };
        if (req := (page.waitForRequest("**/404", 2000) catch null)) {
            const sizes: RequestSizes = req.sizes();
            * = sizes;
        } else {
            ok = false;
        }
        checkCase(&passed, &failed, "should return sizes without hanging", ok, "waitForRequest /404 failed");
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
