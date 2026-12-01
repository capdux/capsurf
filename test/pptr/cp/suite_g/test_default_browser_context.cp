import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    CookieParam,
    EvaluateResult,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[defaultBrowserContext] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn casePageCookies(page: *Page, empty_url: []const u8): bool {
    if (empty_url.len == 0) return false;
    page.goto(empty_url, GoToOptions{}) catch return false;
    let ebuf: [128]u8 = undefined;
    * = page.evaluate("document.cookie = 'username=John Doe'", &ebuf) catch EvaluateResult{};
    const cks = page.cookies();
    for (c of cks) {
        if (std.mem.eql(u8, c.name, "username") && std.mem.eql(u8, c.value, "John Doe")) {
            return true;
        }
    }
    return false;
}

fn casePageSetCookie(page: *Page, empty_url: []const u8): bool {
    if (empty_url.len == 0) return false;
    page.goto(empty_url, GoToOptions{}) catch return false;
    const list: [1]CookieParam = [CookieParam{
        name: "username",
        value: "John Doe",
        url: empty_url,
        domain: "127.0.0.1",
        path: "/",
    }];
    page.setCookie(&list) catch return false;
    let ebuf: [256]u8 = undefined;
    const ev = page.evaluate("document.cookie", &ebuf) catch EvaluateResult{};
    if (ev.has_exception || std.mem.indexOf(u8, ev.value_json, "username=John Doe") == null) {
        return false;
    }
    const cks = page.cookies();
    for (c of cks) {
        if (std.mem.eql(u8, c.name, "username") && std.mem.eql(u8, c.value, "John Doe")) {
            return true;
        }
    }
    return false;
}

fn casePageDeleteCookie(page: *Page, empty_url: []const u8): bool {
    if (empty_url.len == 0) return false;
    page.goto(empty_url, GoToOptions{}) catch return false;
    const list: [2]CookieParam = [
        CookieParam{
            name: "cookie1",
            value: "1",
            url: empty_url,
            domain: "127.0.0.1",
            path: "/",
        },
        CookieParam{
            name: "cookie2",
            value: "2",
            url: empty_url,
            domain: "127.0.0.1",
            path: "/",
        },
    ];
    page.setCookie(&list) catch return false;
    page.deleteCookie("cookie2", "127.0.0.1") catch return false;
    let ebuf: [256]u8 = undefined;
    const ev = page.evaluate("document.cookie", &ebuf) catch EvaluateResult{};
    if (ev.has_exception) return false;
    if (std.mem.indexOf(u8, ev.value_json, "cookie1=1") == null) return false;
    if (std.mem.indexOf(u8, ev.value_json, "cookie2=2") != null) return false;
    const cks = page.cookies();
    let found_c1 = false;
    let found_c2 = false;
    for (c of cks) {
        if (std.mem.eql(u8, c.name, "cookie1") && std.mem.eql(u8, c.value, "1")) found_c1 = true;
        if (std.mem.eql(u8, c.name, "cookie2")) found_c2 = true;
    }
    return found_c1 && !found_c2;
}

pub fn runDefaultBrowserContextSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 3 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 3 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 3 };

    let ubuf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "";

    if (matchCase(case_filter, "page.cookies")) {
        const ok = casePageCookies(page, empty_url);
        checkCase(ok, "1. page.cookies() should work", *passed, *failed);
    }

    if (matchCase(case_filter, "page.setCookie")) {
        const ok = casePageSetCookie(page, empty_url);
        checkCase(ok, "2. page.setCookie() should work", *passed, *failed);
    }

    if (matchCase(case_filter, "page.deleteCookie")) {
        const ok = casePageDeleteCookie(page, empty_url);
        checkCase(ok, "3. page.deleteCookie() should work", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
