import {
    Puppeteer,
    Browser,
    BrowserContext,
    Page,
    LaunchOptions,
    GoToOptions,
    Cookie,
    CookieParam,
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
        std.debug.print("[browsercontext-cookies] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn checkCookiesLen(ctx: *BrowserContext, expected: usize): bool {
    return ctx.cookies().len == expected;
}

fn checkFirstCookie(ctx: *BrowserContext, name: []const u8, value: []const u8, domain: []const u8): bool {
    const list = ctx.cookies();
    if (list.len != 1) return false;
    return std.mem.eql(u8, list[0].name, name) && std.mem.eql(u8, list[0].value, value) && std.mem.eql(u8, list[0].domain, domain);
}

fn checkDefaultSameSite(ctx: *BrowserContext, name: []const u8): bool {
    const list = ctx.cookies();
    if (list.len < 1) return false;
    const c = list[0];
    return std.mem.eql(u8, c.name, name) && (std.mem.eql(u8, c.same_site, "Default") || std.mem.eql(u8, c.same_site, "Lax") || c.same_site.len == 0);
}

fn checkRemainingCookieName(ctx: *BrowserContext, name: []const u8): bool {
    const list = ctx.cookies();
    if (list.len != 1) return false;
    return std.mem.eql(u8, list[0].name, name);
}

fn caseCookieVisibleInPage(browser: *Browser, empty_url: []const u8, passed: *u32, failed: *u32) {
    let ok = false;
    const page = browser.newPage() catch null;
    if (*pg := page) {
        let params: [1]CookieParam = [CookieParam{
            name: "infoCookie",
            value: "secret",
            domain: "127.0.0.1",
            path: "/",
            http_only: false,
            secure: false,
        }];
        let step_ok = true;
        browser.defaultBrowserContext().setCookie(&params) catch {
            step_ok = false;
        };
        pg.goto(empty_url, GoToOptions{}) catch {
            step_ok = false;
        };
        if (step_ok) {
            let ebuf: [256]u8 = undefined;
            const eval_res = pg.evaluate("document.cookie", &ebuf) catch null;
            if (res := eval_res) {
                if (std.mem.indexOf(u8, res.value_json, "infoCookie=secret") != null) {
                    ok = true;
                }
            }
        }
        browser.defaultBrowserContext().deleteCookie("infoCookie", "127.0.0.1") catch {};
    }
    checkCase(ok, "3. setCookie visible in page document.cookie", passed, failed);
}

fn caseCookieCreatedInPage(browser: *Browser, empty_url: []const u8, passed: *u32, failed: *u32) {
    let ok = false;
    const page = browser.newPage() catch null;
    if (*pg := page) {
        let step_ok = true;
        pg.goto(empty_url, GoToOptions{}) catch {
            step_ok = false;
        };
        if (step_ok) {
            let ebuf: [256]u8 = undefined;
            * = pg.evaluate("document.cookie = 'pageCookie=secret'", &ebuf) catch {};
            const pg_cookies = pg.cookies();
            let found_in_page = false;
            for (c of pg_cookies) {
                if (std.mem.eql(u8, c.name, "pageCookie") && std.mem.eql(u8, c.value, "secret")) {
                    found_in_page = true;
                }
            }
            const ctx_cookies = browser.defaultBrowserContext().cookies();
            let found_in_ctx = false;
            for (c of ctx_cookies) {
                if (std.mem.eql(u8, c.name, "pageCookie") && std.mem.eql(u8, c.value, "secret")) {
                    found_in_ctx = true;
                }
            }
            if (found_in_page && found_in_ctx) ok = true;
        }
    }
    checkCase(ok, "6. BrowserContext.cookies should find cookie created in page", passed, failed);
}

pub fn runBrowserContextCookiesSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 6 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 6 };
    defer browser.deinit();

    let url_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "http://127.0.0.1:19816/empty.html";

    // 1. BrowserContext.cookies: should find no cookies in new context
    if (matchCase(case_filter, "no cookies in new context")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            if (checkCookiesLen(*ctx, 0)) ok = true;
            ctx.close() catch {};
        }
        checkCase(ok, "1. should find no cookies in new context", *passed, *failed);
    }

    // 2. BrowserContext.setCookie & cookies: should set cookie and read it back
    if (matchCase(case_filter, "setCookie")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            let params: [1]CookieParam = [CookieParam{
                name: "infoCookie",
                value: "secret",
                domain: "127.0.0.1",
                path: "/",
                http_only: false,
                secure: false,
            }];
            let set_ok = true;
            ctx.setCookie(&params) catch {
                set_ok = false;
            };
            if (set_ok && checkFirstCookie(*ctx, "infoCookie", "secret", "127.0.0.1")) {
                ok = true;
            }
            ctx.close() catch {};
        }
        checkCase(ok, "2. BrowserContext.setCookie & cookies", *passed, *failed);
    }

    // 3. BrowserContext.setCookie visible in page document.cookie
    if (matchCase(case_filter, "document.cookie")) {
        caseCookieVisibleInPage(*browser, empty_url, *passed, *failed);
    }

    // 4. BrowserContext.cookies: should properly report Default sameSite cookie
    if (matchCase(case_filter, "Default sameSite")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            let params: [1]CookieParam = [CookieParam{
                name: "defaultSameSite",
                value: "b",
                domain: "127.0.0.1",
                path: "/",
                same_site: "Default",
            }];
            let set_ok = true;
            ctx.setCookie(&params) catch {
                set_ok = false;
            };
            if (set_ok && checkDefaultSameSite(*ctx, "defaultSameSite")) {
                ok = true;
            }
            ctx.deleteCookie("defaultSameSite", "127.0.0.1") catch {};
            ctx.close() catch {};
        }
        checkCase(ok, "4. should properly report Default sameSite cookie", *passed, *failed);
    }

    // 5. BrowserContext.deleteCookie: should delete cookies
    if (matchCase(case_filter, "deleteCookie")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            let params: [2]CookieParam = [
                CookieParam{
                    name: "cookie1",
                    value: "1",
                    domain: "127.0.0.1",
                    path: "/",
                },
                CookieParam{
                    name: "cookie2",
                    value: "2",
                    domain: "127.0.0.1",
                    path: "/",
                },
            ];
            let step_ok = true;
            ctx.setCookie(&params) catch {
                step_ok = false;
            };
            const had_two = checkCookiesLen(*ctx, 2);
            ctx.deleteCookie("cookie1", "127.0.0.1") catch {
                step_ok = false;
            };
            const has_cookie2 = checkRemainingCookieName(*ctx, "cookie2");
            if (step_ok && had_two && has_cookie2) {
                ok = true;
            }
            ctx.close() catch {};
        }
        checkCase(ok, "5. BrowserContext.deleteCookie should delete cookies", *passed, *failed);
    }

    // 6. BrowserContext.cookies: should find cookie created in page
    if (matchCase(case_filter, "created in page")) {
        caseCookieCreatedInPage(*browser, empty_url, *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
