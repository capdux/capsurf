import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    ClickOptions,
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
        std.debug.print("[download] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runDownloadSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 2 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 2 };
    defer browser.deinit();

    // 1. Browser.createBrowserContext lifecycle
    if (matchCase(case_filter, "createBrowserContext")) {
        let ok = false;
        let ctx_opt = browser.createBrowserContext() catch null;
        if (*ctx := ctx_opt) {
            if (ctx.isIncognito() && !ctx.isClosed() && ctx.id().len > 0) {
                ctx.close() catch {};
                if (ctx.isClosed()) ok = true;
            }
        }
        checkCase(ok, "1. Browser.createBrowserContext lifecycle", *passed, *failed);
    }

    // 2. download.html navigation and #download link click
    if (matchCase(case_filter, "download")) {
        let ok = false;
        let page_opt = browser.newPage() catch null;
        if (page := page_opt) {
            let ubuf: [128]u8 = undefined;
            const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/download.html", .{http_port}) catch "";
            if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
                if ((page.click("#download", ClickOptions{}) catch null) != null) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "2. download.html navigation and #download click", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
