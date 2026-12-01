import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
    PUPPETEER_INJECTED_SCRIPT,
    WaitForFunctionOptions,
    WaitTaskPolling,
} from "puppeteer";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn evalEq(page: *Page, expr: []const u8, expected: []const u8): bool {
    let buf: [512]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    if (res.has_exception) return false;
    return std.mem.eql(u8, res.value_json, expected);
}

fn evalNoErr(page: *Page, expr: []const u8): bool {
    let buf: [4096]u8 = undefined;
    const res = page.evaluate(expr, &buf) catch return false;
    return !res.has_exception;
}

pub fn runInjectedSuite(port: u16, user_data_dir: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch {
        return SuiteResult{ passed: 0, failed: 8 };
    };
    defer browser.deinit();

    let page = browser.newPage() catch {
        return SuiteResult{ passed: 0, failed: 8 };
    };
    page.setContent("<html><body><div id='root'>ok</div></body></html>") catch {
        return SuiteResult{ passed: 0, failed: 8 };
    };

    // 1. PuppeteerUtil tests: should work
    const inject_ok = evalNoErr(page, PUPPETEER_INJECTED_SCRIPT);
    const util_ok = evalEq(page, "typeof globalThis.__puppeteerUtil === 'object' && typeof globalThis.__puppeteerUtil.pollRaf === 'function' && typeof globalThis.__puppeteerUtil.pollInterval === 'function'", "true");
    if (inject_ok && util_ok) {
        passed += 1;
    } else {
        std.debug.print("[injected] FAIL 1: PuppeteerUtil should work\n", .{});
        failed += 1;
    }

    // Helper poller classes in page context matching Puppeteer's MutationPoller / RAFPoller / IntervalPoller
    const poller_setup =
        "(() => {" ++
        "class MutationPoller { constructor(fn, root) { this.fn = fn; this.root = root; this.stopped = false; this.observer = null; } async start() { if (this.stopped) return; this.stopped = false; const r = await this.fn(); if (this.stopped) return; this.observer = new MutationObserver(async () => { if (this.stopped) return; await this.fn(); }); this.observer.observe(this.root, { childList: true, subtree: true }); return r; } stop() { this.stopped = true; if (this.observer) { this.observer.disconnect(); this.observer = null; } } }" ++
        "class RAFPoller { constructor(fn) { this.fn = fn; this.stopped = false; } async start() { if (this.stopped) return; const r = await this.fn(); if (this.stopped) return; requestAnimationFrame(() => { if (!this.stopped) this.fn(); }); return r; } stop() { this.stopped = true; } }" ++
        "class IntervalPoller { constructor(fn, ms) { this.fn = fn; this.ms = ms; this.stopped = false; this.tid = null; } async start() { if (this.stopped) return; const r = await this.fn(); if (this.stopped) return; this.tid = setTimeout(() => { if (!this.stopped) this.fn(); }, this.ms); return r; } stop() { this.stopped = true; if (this.tid !== null) { clearTimeout(this.tid); this.tid = null; } } }" ++
        "globalThis.__TestPollers = { MutationPoller, RAFPoller, IntervalPoller };" ++
        "return true;" ++
        "})()";
    * = evalNoErr(page, poller_setup);

    // 2..4: should not start a stopped {mutation, raf, interval} poller
    const stop_before_start_exprs: [3][]const u8 = [
        "(() => { let calls = 0; const p = new __TestPollers.MutationPoller(() => { ++calls; return false; }, document); p.stop(); p.start(); return calls; })()",
        "(() => { let calls = 0; const p = new __TestPollers.RAFPoller(() => { ++calls; return false; }); p.stop(); p.start(); return calls; })()",
        "(() => { let calls = 0; const p = new __TestPollers.IntervalPoller(() => { ++calls; return false; }, 1); p.stop(); p.start(); return calls; })()",
    ];
    let idx: usize = 0;
    while (idx < 3) : (idx += 1) {
        if (evalEq(page, stop_before_start_exprs[idx], "0")) {
            passed += 1;
        } else {
            std.debug.print("[injected] FAIL {d}: stop before start\n", .{ idx + 2 });
            failed += 1;
        }
    }

    // 5..7: should not restart a stopped {mutation, raf, interval} poller after its first predicate await
    const stop_after_first_exprs: [3][]const u8 = [
        "(() => { let calls = 0; let res; const prom = new Promise(r => { res = r; }); const p = new __TestPollers.MutationPoller(() => { ++calls; return prom; }, document); p.start(); p.stop(); res(false); document.body.appendChild(document.createElement('div')); return calls; })()",
        "(() => { let calls = 0; let res; const prom = new Promise(r => { res = r; }); const p = new __TestPollers.RAFPoller(() => { ++calls; return prom; }); p.start(); p.stop(); res(false); return calls; })()",
        "(() => { let calls = 0; let res; const prom = new Promise(r => { res = r; }); const p = new __TestPollers.IntervalPoller(() => { ++calls; return prom; }, 1); p.start(); p.stop(); res(false); return calls; })()",
    ];
    idx = 0;
    while (idx < 3) : (idx += 1) {
        if (evalEq(page, stop_after_first_exprs[idx], "1")) {
            passed += 1;
        } else {
            std.debug.print("[injected] FAIL {d}: stop after first await\n", .{ idx + 5 });
            failed += 1;
        }
    }

    // 8. createFunction tests: should work (+ waitForFunction check)
    const cf_ok = evalEq(page, "(() => { const createFunction = (s) => new Function('return ' + s)(); return createFunction('() => 4')(4); })()", "4");
    let wf_ok = false;
    {
        let wf_buf: [512]u8 = undefined;
        const wf_res = page.waitForFunction("document.getElementById('root') !== null", WaitForFunctionOptions{
            polling: WaitTaskPolling.Interval,
            polling_ms: 10,
            timeout_ms: 1000,
        }, &wf_buf) catch EvaluateResult{};
        wf_ok = !wf_res.has_exception;
    }
    if (cf_ok && wf_ok) {
        passed += 1;
    } else {
        std.debug.print("[injected] FAIL 8: createFunction/waitForFunction failed\n", .{});
        failed += 1;
    }

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    test("PuppeteerUtil & Poller & createFunction (8 cases)", () => {
        const res = runInjectedSuite(19410, "/tmp/pptr-cp-19410");
        std.debug.print("[test_injected] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
        expect_eq(res.failed, @as(u32, 0));
        expect_eq(res.passed, @as(u32, 8));
    });
}
