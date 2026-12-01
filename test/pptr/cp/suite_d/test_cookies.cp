import {
    Puppeteer,
    Browser,
    BrowserContext,
    Page,
    CDPSession,
    Cookie,
    CookieParam,
    LaunchOptions,
    GoToOptions,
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
        std.debug.print("[cookies] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn hasCookieNamed(list: []const Cookie, name: []const u8): bool {
    for (c of list) {
        if (std.mem.eql(u8, c.name, name)) return true;
    }
    return false;
}

fn pageHasCookie(page: *Page, name: []const u8): bool {
    const list = page.cookies();
    return hasCookieNamed(list, name);
}

fn checkHttpOnlyAndLax(page: *Page): bool {
    const list = page.cookies();
    let found_ho = false;
    let found_lax = false;
    for (c of list) {
        if (std.mem.eql(u8, c.name, "ho") && c.http_only && std.mem.eql(u8, c.same_site, "Strict")) {
            found_ho = true;
        }
        if (std.mem.eql(u8, c.name, "laxc") && !c.http_only && std.mem.eql(u8, c.same_site, "Lax")) {
            found_lax = true;
        }
    }
    return found_ho && found_lax;
}

pub fn runCookiesSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 8 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 8 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 8 };
    let sess = page.createCDPSession("") catch return SuiteResult{ passed: 0, failed: 8 };

    let ubuf1: [128]u8 = undefined;
    let ubuf2: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&ubuf1, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "";
    const set_cookie_url = std.fmt.bufPrint(&ubuf2, "http://127.0.0.1:{d}/set-cookie.html", .{http_port}) catch "";

    // 1. should return no cookies in pristine browser context
    if (matchCase(case_filter, "pristine")) {
        const ok = page.cookies().len == 0;
        checkCase(ok, "1. should return no cookies in pristine browser context", *passed, *failed);
    }

    // 2. should get a cookie set via document.cookie & Network.getCookies
    if (matchCase(case_filter, "get a cookie")) {
        let ok = false;
        if (empty_url.len > 0 && (page.goto(empty_url, GoToOptions{}) catch null) != null) {
            let ebuf: [256]u8 = undefined;
            * = page.evaluate("document.cookie = 'username=John Doe'", &ebuf) catch EvaluateResult{};
            const dc = page.evaluate("document.cookie", &ebuf) catch EvaluateResult{};
            let fbuf: [2048]u8 = undefined;
            const resp = sess.sendAndTakeResponse("Network.getCookies", "{}", &fbuf) catch null;
            if (resp != null && std.mem.indexOf(u8, dc.value_json, "username=John Doe") != null &&
                std.mem.indexOf(u8, resp.?.result_json, "John Doe") != null)
            {
                ok = true;
            }
        }
        checkCase(ok, "2. should get a cookie", *passed, *failed);
    }

    // 3. should set cookie via Page.setCookie
    if (matchCase(case_filter, "Page.setCookie")) {
        let ok = false;
        let c1: [1]CookieParam = undefined;
        c1[0] = CookieParam{
            name: "k1",
            value: "v1",
            domain: "127.0.0.1",
            path: "/",
            http_only: false,
            secure: false,
        };
        if ((page.setCookie(c1[0..1]) catch null) != null) {
            const has_k1 = pageHasCookie(page, "k1");
            let ebuf: [256]u8 = undefined;
            const dc = page.evaluate("document.cookie", &ebuf) catch EvaluateResult{};
            if (has_k1 && std.mem.indexOf(u8, dc.value_json, "k1=v1") != null) {
                ok = true;
            }
        }
        checkCase(ok, "3. should set cookie via Page.setCookie", *passed, *failed);
    }

    // 4. should properly report httpOnly & sameSite cookies
    if (matchCase(case_filter, "httpOnly")) {
        let ok = false;
        let c_sec: [2]CookieParam = undefined;
        c_sec[0] = CookieParam{
            name: "ho",
            value: "secret",
            domain: "127.0.0.1",
            path: "/",
            http_only: true,
            secure: false,
            same_site: "Strict",
        };
        c_sec[1] = CookieParam{
            name: "laxc",
            value: "ok",
            domain: "127.0.0.1",
            path: "/",
            http_only: false,
            secure: false,
            same_site: "Lax",
        };
        if ((page.setCookie(c_sec[0..2]) catch null) != null) {
            if (checkHttpOnlyAndLax(page)) ok = true;
        }
        checkCase(ok, "4. should properly report httpOnly & sameSite cookies", *passed, *failed);
    }

    // 5. should set multiple cookies
    if (matchCase(case_filter, "multiple cookies")) {
        let ok = false;
        let multi: [2]CookieParam = undefined;
        multi[0] = CookieParam{ name: "m1", value: "one", domain: "127.0.0.1", path: "/" };
        multi[1] = CookieParam{ name: "m2", value: "two", domain: "127.0.0.1", path: "/" };
        if ((page.setCookie(multi[0..2]) catch null) != null) {
            let ebuf: [512]u8 = undefined;
            const dc = page.evaluate("document.cookie", &ebuf) catch EvaluateResult{};
            if (std.mem.indexOf(u8, dc.value_json, "m1=one") != null &&
                std.mem.indexOf(u8, dc.value_json, "m2=two") != null)
            {
                ok = true;
            }
        }
        checkCase(ok, "5. should set multiple cookies", *passed, *failed);
    }

    // 6. should isolate cookies in browser contexts
    if (matchCase(case_filter, "isolate cookies")) {
        let ok = false;
        const ctx_opt = browser.createBrowserContext() catch null;
        if (ctx_opt != null) {
            let c2 = ctx_opt.?;
            let iso: [1]CookieParam = undefined;
            iso[0] = CookieParam{ name: "iso_only", value: "xyz", domain: "127.0.0.1", path: "/" };
            if ((c2.setCookie(iso[0..1]) catch null) != null) {
                if (hasCookieNamed(c2.cookies(), "iso_only") && !hasCookieNamed(page.cookies(), "iso_only")) {
                    ok = true;
                }
            }
            c2.close() catch {};
        }
        checkCase(ok, "6. should isolate cookies in browser contexts", *passed, *failed);
    }

    // 7. should delete cookie
    if (matchCase(case_filter, "delete cookie")) {
        let ok = false;
        if ((page.deleteCookie("k1", "127.0.0.1") catch null) != null) {
            let ebuf: [512]u8 = undefined;
            const dc = page.evaluate("document.cookie", &ebuf) catch EvaluateResult{};
            if (!hasCookieNamed(page.cookies(), "k1") && std.mem.indexOf(u8, dc.value_json, "k1=v1") == null) {
                ok = true;
            }
        }
        checkCase(ok, "7. should delete cookie", *passed, *failed);
    }

    // 8. should receive Set-Cookie from HTTP response
    if (matchCase(case_filter, "Set-Cookie")) {
        let ok = false;
        if (set_cookie_url.len > 0 && (page.goto(set_cookie_url, GoToOptions{}) catch null) != null) {
            let ebuf: [512]u8 = undefined;
            const dc = page.evaluate("document.cookie", &ebuf) catch EvaluateResult{};
            if (std.mem.indexOf(u8, dc.value_json, "srv=hello") != null) {
                ok = true;
            }
        }
        checkCase(ok, "8. should receive Set-Cookie from HTTP response", *passed, *failed);
    }

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    const res = runCookiesSuite(19701, 19706, "/tmp/pptr-cp-19701", "");
    std.debug.print("[test_cookies] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
    if (res.failed != 0) std.process.exit(1);
}
