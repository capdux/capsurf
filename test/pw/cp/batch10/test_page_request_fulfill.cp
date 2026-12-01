import { chromium, Browser, Page, LaunchOptions, GotoOptions, Route, FulfillOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn extractCdpValue(raw: []const u8): []const u8 {
    const key = "\"value\":";
    const idx = std.mem.indexOf(u8, raw, key) orelse return "";
    const rest = std.mem.trimStart(u8, raw[idx + key.len ..], " \t");
    if (rest.len == 0) return "";
    if (rest[0] == '"') {
        const end_q = std.mem.indexOfScalarPos(u8, rest, 1, '"') orelse return "";
        return rest[1..end_q];
    }
    let end: usize = 0;
    while (end < rest.len && rest[end] != ',' && rest[end] != '}' && rest[end] != ' ' && rest[end] != '\n') : (end += 1) {}
    return rest[0..end];
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_request_fulfill] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_request_fulfill] FAIL: {s}\n", .{name});
    }
}

fn onFulfillBasic(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(FulfillOptions{
        status: 201,
        headers_json: "{\"foo\":\"bar\"}",
        content_type: "text/html",
        body: "Yo, page!",
    }) catch {};
}

fn onFulfill422(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(FulfillOptions{
        status: 422,
        content_type: "text/plain",
        body: "Yo, page!",
    }) catch {};
}

fn onFulfill430(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(FulfillOptions{
        status: 430,
        content_type: "text/plain",
        body: "Yo, page!",
    }) catch {};
}

fn onFulfillJson(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(FulfillOptions{
        status: 200,
        content_type: "application/json",
        body: "{\"hello\":\"world\"}",
    }) catch {};
}

fn onFulfillEmpty(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(FulfillOptions{
        status: 200,
        content_type: "text/plain",
        body: "",
    }) catch {};
}

fn onFulfillSvg(ctx: usize, r: *Route) {
    * = ctx;
    r.fulfill(FulfillOptions{
        status: 200,
        content_type: "image/svg+xml ; charset=utf-8",
        body: "<svg width='50' height='50' xmlns='http://www.w3.org/2000/svg'><rect x='10' y='10' width='30' height='30'/></svg>",
    }) catch {};
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_request_fulfill] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_request_fulfill] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_request_fulfill] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        page.route("**/*", onFulfillBasic, 0) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            const txt = page.evaluate("document.body ? document.body.textContent : ''") catch "";
            const hv = resp.headerValue("foo") ?? "";
            ok = resp.status == 201 && std.mem.eql(u8, hv, "bar") && std.mem.indexOf(u8, txt, "Yo, page!") != null;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should work with status code 422
    if (shouldRunCase(case_filter, "should work with status code 422")) {
        page.route("**/*", onFulfill422, 0) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            const txt = page.evaluate("document.body ? document.body.textContent : ''") catch "";
            ok = resp.status == 422 && std.mem.indexOf(u8, txt, "Yo, page!") != null;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should work with status code 422", ok);
    }

    // 3. should fulfill with unassigned status codes
    if (shouldRunCase(case_filter, "should fulfill with unassigned status codes")) {
        * = page.goto(empty_url, GotoOptions{}) catch null;
        page.route("**/data.json", onFulfill430, 0) catch {};
        const res = page.evaluate("fetch('/data.json').then(r => String(r.status))") catch "";
        page.unroute("**/data.json");
        checkCase(&passed, &failed, "should fulfill with unassigned status codes", std.mem.indexOf(u8, res, "430") != null);
    }

    // 4. should fulfill json
    if (shouldRunCase(case_filter, "should fulfill json")) {
        * = page.goto(empty_url, GotoOptions{}) catch null;
        page.route("**/data.json", onFulfillJson, 0) catch {};
        const res = page.evaluate("fetch('/data.json').then(r => r.json()).then(j => j.hello)") catch "";
        page.unroute("**/data.json");
        checkCase(&passed, &failed, "should fulfill json", std.mem.indexOf(u8, res, "world") != null);
    }

    // 5. should fulfill with empty body
    if (shouldRunCase(case_filter, "should fulfill with empty body")) {
        page.route("**/*", onFulfillEmpty, 0) catch {};
        let ok = false;
        if (resp := (page.goto(empty_url, GotoOptions{}) catch null)) {
            const txt = page.evaluate("document.body ? document.body.textContent : ''") catch "";
            ok = resp.status == 200 && extractCdpValue(txt).len == 0;
        } else {
        }
        page.unroute("**/*");
        checkCase(&passed, &failed, "should fulfill with empty body", ok);
    }

    // 6. should allow mocking svg with charset
    if (shouldRunCase(case_filter, "should allow mocking svg with charset")) {
        * = page.goto(empty_url, GotoOptions{}) catch null;
        page.route("**/does-not-exist.svg", onFulfillSvg, 0) catch {};
        const res = page.evaluate(
            "fetch('/does-not-exist.svg').then(r => r.text()).then(t => t.includes('<svg') ? 'ok' : 'bad')"
        ) catch "";
        page.unroute("**/does-not-exist.svg");
        checkCase(&passed, &failed, "should allow mocking svg with charset", std.mem.indexOf(u8, res, "ok") != null);
    }

    // 7. should not go to the network for fulfilled requests
    if (shouldRunCase(case_filter, "should not go to the network for fulfilled requests")) {
        const before = srv.getReqCount();
        page.route("**/empty.html", onFulfillEmpty, 0) catch {};
        * = page.goto(empty_url, GotoOptions{}) catch null;
        page.unroute("**/empty.html");
        const after = srv.getReqCount();
        checkCase(&passed, &failed, "should not go to the network for fulfilled requests", before == after);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
