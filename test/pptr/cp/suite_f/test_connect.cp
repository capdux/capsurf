import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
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
        std.debug.print("[connect] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runConnectSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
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

    // 1. should be able to connect twice and evaluate expressions
    if (matchCase(case_filter, "connect twice")) {
        let ok = false;
        const ws = browser.wsEndpoint();
        let b1_opt = Puppeteer.connect(alloc, ws) catch null;
        if (*b1 := b1_opt) {
            let step1_ok = false;
            const p1 = b1.newPage() catch null;
            if (*pg1 := p1) {
                let ebuf1: [64]u8 = undefined;
                const r1 = pg1.evaluate("7 * 8", &ebuf1) catch null;
                if (res1 := r1) {
                    if (std.mem.eql(u8, res1.value_json, "56")) {
                        step1_ok = true;
                    }
                }
            }
            b1.disconnect();
            const disc1 = !b1.isConnected();
            b1.deinit();

            if (step1_ok && disc1) {
                let b2_opt = Puppeteer.connect(alloc, ws) catch null;
                if (*b2 := b2_opt) {
                    const p2 = b2.newPage() catch null;
                    if (*pg2 := p2) {
                        let ebuf2: [64]u8 = undefined;
                        const r2 = pg2.evaluate("8 * 7", &ebuf2) catch null;
                        if (res2 := r2) {
                            if (std.mem.eql(u8, res2.value_json, "56")) {
                                ok = true;
                            }
                        }
                    }
                    b2.disconnect();
                    b2.deinit();
                }
            }
        }
        checkCase(ok, "1. should connect twice via wsEndpoint and evaluate", *passed, *failed);
    }

    // 2. should keep host browser connected after remote disconnect
    if (matchCase(case_filter, "remote disconnect")) {
        let ok = false;
        const ws = browser.wsEndpoint();
        let rb_opt = Puppeteer.connect(alloc, ws) catch null;
        if (*rb := rb_opt) {
            rb.disconnect();
            rb.deinit();
            if (browser.isConnected()) {
                const p3 = browser.newPage() catch null;
                if (p3 != null) ok = true;
            }
        }
        checkCase(ok, "2. should keep host browser connected after remote disconnect", *passed, *failed);
    }

    // 3. should fail when trying to connect to non-existing browser
    if (matchCase(case_filter, "non-existing browser")) {
        let failed_as_expected = false;
        let bad_opt = Puppeteer.connect(alloc, "ws://127.0.0.1:19819/devtools/browser/nonexistent") catch null;
        if (*bad := bad_opt) {
            bad.disconnect();
            bad.deinit();
        } else {
            failed_as_expected = true;
        }
        checkCase(failed_as_expected, "3. should fail when connecting to non-existing browser", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
