import {
    Puppeteer,
    Browser,
    BrowserContext,
    Page,
    TargetType,
    LaunchOptions,
    ConnectOptions,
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
        std.debug.print("[browser] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn containsCaseInsensitive(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i..i + needle.len], needle)) return true;
    }
    return false;
}

pub fn runBrowserSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 9 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 9 };
    defer browser.deinit();

    // 1. Browser.version: should return version
    if (matchCase(case_filter, "version")) {
        let vbuf: [256]u8 = undefined;
        let ok = false;
        const ver = browser.version(&vbuf) catch "";
        if (ver.len > 0 && (containsCaseInsensitive(ver, "chrome") || containsCaseInsensitive(ver, "capsurf") || containsCaseInsensitive(ver, "headless"))) {
            ok = true;
        }
        checkCase(ok, "1. Browser.version should return version", *passed, *failed);
    }

    // 2. Browser.userAgent: should include Browser engine & name
    if (matchCase(case_filter, "userAgent")) {
        let uabuf: [512]u8 = undefined;
        let ok = false;
        const ua = browser.userAgent(&uabuf) catch "";
        if (ua.len > 0 && (std.mem.indexOf(u8, ua, "Chrome") != null || std.mem.indexOf(u8, ua, "WebKit") != null || std.mem.indexOf(u8, ua, "CapSurf") != null || std.mem.indexOf(u8, ua, "Mozilla") != null)) {
            ok = true;
        }
        checkCase(ok, "2. Browser.userAgent should include engine/name", *passed, *failed);
    }

    // 3. Browser.target: should return browser target
    if (matchCase(case_filter, "target")) {
        const tgt = browser.target();
        const ok = (tgt.target_type == TargetType.Browser);
        checkCase(ok, "3. Browser.target should return browser target", *passed, *failed);
    }

    // 4. Browser.wsEndpoint & executablePath
    if (matchCase(case_filter, "wsEndpoint")) {
        const ws = browser.wsEndpoint();
        const exe = browser.executablePath();
        const ok = (ws.len > 0 && std.mem.startsWith(u8, ws, "ws://") && std.mem.eql(u8, exe, EXEC_PATH));
        checkCase(ok, "4. Browser.wsEndpoint & executablePath", *passed, *failed);
    }

    // 5. Browser.connected: should set connected state via connect() and disconnect()
    if (matchCase(case_filter, "connected")) {
        let ok = false;
        const ws = browser.wsEndpoint();
        let remote = Puppeteer.connect(alloc, ws) catch null;
        if (*rb := remote) {
            const was_conn = rb.connected() && rb.isConnected();
            rb.disconnect();
            const after_disc = !rb.connected() && !rb.isConnected();
            rb.deinit();
            if (was_conn && after_disc) ok = true;
        }
        checkCase(ok, "5. Browser.connected state on connect/disconnect", *passed, *failed);
    }

    // 6. Browser.process: keep connected after the last page is closed
    if (matchCase(case_filter, "last page is closed")) {
        let ok = false;
        const p1 = browser.newPage() catch null;
        if (*page1 := p1) {
            const pages_before = browser.pages();
            let closed_all = true;
            for (pg of pages_before) {
                pg.close() catch {
                    closed_all = false;
                };
            }
            const still_conn = browser.connected();
            const p2 = browser.newPage() catch null;
            if (closed_all && still_conn && p2 != null) {
                ok = true;
            }
        }
        checkCase(ok, "6. Browser should keep connected after last page is closed", *passed, *failed);
    }

    // 7. Browser.targets: should list targets including page target
    if (matchCase(case_filter, "targets")) {
        const tgts = browser.targets();
        let has_page = false;
        for (t of tgts) {
            if (t.target_type == TargetType.Page) {
                has_page = true;
            }
        }
        checkCase(has_page && tgts.len > 0, "7. Browser.targets lists page target", *passed, *failed);
    }

    // 8. Browser.defaultBrowserContext & browserContexts
    if (matchCase(case_filter, "browserContexts")) {
        const def_ctx = browser.defaultBrowserContext();
        const ctxs = browser.browserContexts();
        const ok = (!def_ctx.isIncognito() && !def_ctx.isClosed() && ctxs.len >= 1);
        checkCase(ok, "8. Browser.defaultBrowserContext & browserContexts", *passed, *failed);
    }

    // 9. Browser.createBrowserContext: incognito context creation and close
    if (matchCase(case_filter, "createBrowserContext")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            if (ctx.isIncognito() && !ctx.isClosed() && ctx.id().len > 0) {
                ctx.close() catch {};
                if (ctx.isClosed()) ok = true;
            }
        }
        checkCase(ok, "9. Browser.createBrowserContext incognito & close", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
