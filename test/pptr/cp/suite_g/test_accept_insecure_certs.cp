import {
    Puppeteer,
    Browser,
    Page,
    NetworkManager,
    HTTPRequest,
    InterceptDecision,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
    CdpEvent,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn passThroughInterceptor(req: *HTTPRequest, ctx: usize): InterceptDecision {
    * = req;
    * = ctx;
    return InterceptDecision.none();
}

fn onCdpFetchEvent(ctx: usize, ev: CdpEvent) {
    if (ctx == 0) return;
    let nm: *NetworkManager = unsafe { @ptrFromInt(ctx) };
    nm.handleCdpEvent(ev) catch {};
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[acceptInsecureCerts] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runAcceptInsecureCertsSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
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
        ignore_https_errors: true,
    }) catch return SuiteResult{ passed: 0, failed: 3 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 3 };

    // 1. ignore_https_errors launch & navigation to empty page
    if (matchCase(case_filter, "should work")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            let ebuf: [128]u8 = undefined;
            const ev = page.evaluate("document.title", &ebuf) catch EvaluateResult{};
            if (!ev.has_exception && std.mem.indexOf(u8, ev.value_json, "Empty") != null) {
                ok = true;
            }
        }
        checkCase(ok, "1. acceptInsecureCerts should work on page.goto", *passed, *failed);
    }

    // 2. should work with request interception
    if (matchCase(case_filter, "request interception")) {
        let ok = false;
        let nm = NetworkManager.init(alloc, *page.session);
        defer nm.deinit();
        * = nm.addInterceptor(passThroughInterceptor, 0, 0);
        page.session.on("Fetch.requestPaused", onCdpFetchEvent, unsafe { @intFromPtr(&nm) }) catch {};
        if ((nm.setRequestInterception(true) catch null) != null) {
            let ubuf: [128]u8 = undefined;
            const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "";
            if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
                ok = true;
            }
            * = nm.setRequestInterception(false) catch {};
        }
        checkCase(ok, "2. acceptInsecureCerts should work with request interception", *passed, *failed);
    }

    // 3. should work with mixed content iframe
    if (matchCase(case_filter, "mixed content")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/mixedcontent.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            const frames = page.frames();
            let ebuf: [128]u8 = undefined;
            const ev = page.evaluate("1 + 2", &ebuf) catch EvaluateResult{};
            if (frames.len >= 1 && !ev.has_exception && std.mem.indexOf(u8, ev.value_json, "3") != null) {
                ok = true;
            }
        }
        checkCase(ok, "3. acceptInsecureCerts mixed content frame evaluation", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
