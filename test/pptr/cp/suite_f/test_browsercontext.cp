import {
    Puppeteer,
    Browser,
    BrowserContext,
    Page,
    LaunchOptions,
    GoToOptions,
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
        std.debug.print("[browsercontext] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn caseHasDefaultContext(browser: *Browser, passed: *u32, failed: *u32) {
    const ctxs_len = browser.browserContexts().len;
    const def_ctx = browser.defaultBrowserContext();
    const ok = (ctxs_len >= 1 && !def_ctx.isIncognito() && !def_ctx.isClosed());
    checkCase(ok, "1. should have default context", passed, failed);
}

fn caseCannotCloseDefaultContext(browser: *Browser, passed: *u32, failed: *u32) {
    const def_ctx = browser.defaultBrowserContext();
    let threw = false;
    def_ctx.close() catch {
        threw = true;
    };
    const ok = (threw && !def_ctx.isClosed());
    checkCase(ok, "2. should not be able to close default context", passed, failed);
}

fn caseOverridePermissions(browser: *Browser, empty_url: []const u8, passed: *u32, failed: *u32) {
    let ok = false;
    const page = browser.newPage() catch null;
    if (*pg := page) {
        let nav_ok = true;
        pg.goto(empty_url, GoToOptions{}) catch {
            nav_ok = false;
        };
        if (nav_ok) {
            let perm_ok = true;
            let is_granted = false;
            browser.defaultBrowserContext().overridePermissions(empty_url, "[\"geolocation\"]") catch {
                perm_ok = false;
            };
            let ebuf: [256]u8 = undefined;
            const granted_res = pg.evaluate("navigator.permissions.query({name:'geolocation'}).then(r=>r.state)", &ebuf) catch null;
            if (gr := granted_res) {
                if (std.mem.indexOf(u8, gr.value_json, "granted") != null) is_granted = true;
            }
            browser.defaultBrowserContext().clearPermissionOverrides() catch {
                perm_ok = false;
            };
            if (perm_ok && is_granted) ok = true;
        }
    }
    checkCase(ok, "7. BrowserContext.overridePermissions & clearPermissionOverrides", passed, failed);
}

pub fn runBrowserContextSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 7 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 7 };
    defer browser.deinit();

    let url_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "http://127.0.0.1:19815/empty.html";

    // 1. should have default context
    if (matchCase(case_filter, "should have default context")) {
        caseHasDefaultContext(*browser, *passed, *failed);
    }

    // 2. should not be able to close default context
    if (matchCase(case_filter, "should not be able to close default context")) {
        caseCannotCloseDefaultContext(*browser, *passed, *failed);
    }

    // 3. should create new context
    if (matchCase(case_filter, "should create new context")) {
        const before_len = browser.browserContexts().len;
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            const after_create = browser.browserContexts().len;
            const is_incog = ctx.isIncognito();
            const has_id = ctx.id().len > 0;
            let closed_ok = true;
            ctx.close() catch {
                closed_ok = false;
            };
            if (before_len >= 1 && after_create == before_len + 1 && is_incog && has_id && closed_ok && ctx.isClosed()) {
                ok = true;
            }
        }
        checkCase(ok, "3. should create new context", *passed, *failed);
    }

    // 4. should provide a context id
    if (matchCase(case_filter, "should provide a context id")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            const cid = ctx.id();
            ctx.close() catch {};
            if (cid.len > 0) ok = true;
        }
        checkCase(ok, "4. should provide a context id", *passed, *failed);
    }

    // 5. should work across sessions
    if (matchCase(case_filter, "should work across sessions")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            const ws = browser.wsEndpoint();
            let remote = Puppeteer.connect(alloc, ws) catch null;
            if (*rb := remote) {
                const r_ctxs = rb.browserContexts();
                if (r_ctxs.len >= 2) ok = true;
                rb.disconnect();
                rb.deinit();
            }
            ctx.close() catch {};
        }
        checkCase(ok, "5. should work across sessions", *passed, *failed);
    }

    // 6. should isolate cookies between browser contexts
    if (matchCase(case_filter, "should isolate")) {
        let ok = false;
        let ctx1_opt = browser.createBrowserContext() catch null;
        let ctx2_opt = browser.createBrowserContext() catch null;
        if (*c1 := ctx1_opt) {
            if (*c2 := ctx2_opt) {
                let set_ok = true;
                let c1_params: [1]CookieParam = [CookieParam{
                    name: "ctx_key",
                    value: "ctx1_val",
                    domain: "127.0.0.1",
                    path: "/",
                }];
                c1.setCookie(&c1_params) catch {
                    set_ok = false;
                };
                const c1_cookies = c1.cookies();
                const c2_cookies = c2.cookies();
                if (set_ok && c1_cookies.len == 1 && std.mem.eql(u8, c1_cookies[0].value, "ctx1_val") && c2_cookies.len == 0) {
                    ok = true;
                }
                c2.close() catch {};
            }
            c1.close() catch {};
        }
        checkCase(ok, "6. should isolate cookies between contexts", *passed, *failed);
    }

    // 7. BrowserContext.overridePermissions & clearPermissionOverrides
    if (matchCase(case_filter, "overridePermissions")) {
        caseOverridePermissions(*browser, empty_url, *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
