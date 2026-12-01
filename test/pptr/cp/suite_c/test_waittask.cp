import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    LaunchOptions,
    WaitForSelectorOptions,
    WaitForFunctionOptions,
    WaitTaskPolling,
    EvaluateResult,
} from "puppeteer";

@c {
    fn usleep(usec: u32): i32;
}

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[waittask] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runWaitTaskSuite(port: u16, user_data_dir: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 8 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 8 };
    page.setContent("<html><body><div id='root'>init</div><span class='item'>first</span></body></html>") catch {};

    // 1. waitForSelector for existing element
    let ok1 = false;
    let q1 = true;
    let el1 = page.waitForSelector("#root", WaitForSelectorOptions{ timeout_ms: 2000 }) catch |e| blk: {
        * = e;
        q1 = false;
        break :blk ElementHandle{};
    };
    if (q1) {
        ok1 = el1.nodeId() > 0;
        el1.dispose() catch {};
    }
    checkCase(ok1, "1. waitForSelector existing element", *passed, *failed);

    // 2. waitForSelector missing element returns error
    let ok2 = false;
    * = page.waitForSelector(".does-not-exist", WaitForSelectorOptions{ timeout_ms: 200 }) catch {
        ok2 = true;
    };
    checkCase(ok2, "2. waitForSelector missing element error", *passed, *failed);

    // 3. waitForSelector after dynamic DOM insertion
    let ok3 = false;
    let ebuf: [256]u8 = undefined;
    const dyn_res = page.evaluate("(() => { const s = document.createElement('section'); s.id = 'dyn'; s.textContent = 'added'; document.body.appendChild(s); return true; })()", &ebuf) catch EvaluateResult{};
    if (!dyn_res.has_exception) {
        let q3 = true;
        let el3 = page.waitForSelector("#dyn", WaitForSelectorOptions{ visible: true, timeout_ms: 2000 }) catch |e| blk: {
            * = e;
            q3 = false;
            break :blk ElementHandle{};
        };
        if (q3) {
            let tbuf: [128]u8 = undefined;
            const tr = el3.evaluate("e => e.textContent", &tbuf) catch EvaluateResult{};
            ok3 = std.mem.eql(u8, tr.value_json, "added");
            el3.dispose() catch {};
        }
    }
    checkCase(ok3, "3. waitForSelector after dynamic DOM insertion", *passed, *failed);

    // 4. waitForFunction with WaitTaskPolling.Interval
    let ok4 = false;
    * = page.evaluate("window.__ready = true", &ebuf) catch EvaluateResult{};
    let wf_buf4: [512]u8 = undefined;
    const wf4 = page.waitForFunction("window.__ready === true", WaitForFunctionOptions{
        polling: WaitTaskPolling.Interval,
        polling_ms: 10,
        timeout_ms: 1500,
    }, &wf_buf4) catch EvaluateResult{ has_exception: true };
    ok4 = !wf4.has_exception;
    checkCase(ok4, "4. waitForFunction Interval polling", *passed, *failed);

    // 5. waitForFunction with WaitTaskPolling.Raf
    let ok5 = false;
    let wf_buf5: [512]u8 = undefined;
    const wf5 = page.waitForFunction("document.getElementById('root') !== null", WaitForFunctionOptions{
        polling: WaitTaskPolling.Raf,
        timeout_ms: 1500,
    }, &wf_buf5) catch EvaluateResult{ has_exception: true };
    ok5 = !wf5.has_exception;
    checkCase(ok5, "5. waitForFunction Raf polling", *passed, *failed);

    // 6. waitForFunction with WaitTaskPolling.Mutation
    let ok6 = false;
    let wf_buf6: [512]u8 = undefined;
    const wf6 = page.waitForFunction("document.querySelectorAll('.item').length === 1", WaitForFunctionOptions{
        polling: WaitTaskPolling.Mutation,
        timeout_ms: 1500,
    }, &wf_buf6) catch EvaluateResult{ has_exception: true };
    ok6 = !wf6.has_exception;
    checkCase(ok6, "6. waitForFunction Mutation polling", *passed, *failed);

    // 7. waitForFunction delayed truthy via setTimeout
    let ok7 = false;
    * = page.evaluate("setTimeout(() => { window.__delayed = 42; }, 25);", &ebuf) catch EvaluateResult{};
    let wf_buf7: [512]u8 = undefined;
    const wf7 = page.waitForFunction("window.__delayed === 42", WaitForFunctionOptions{
        polling: WaitTaskPolling.Interval,
        polling_ms: 10,
        timeout_ms: 2000,
    }, &wf_buf7) catch EvaluateResult{ has_exception: true };
    ok7 = !wf7.has_exception;
    checkCase(ok7, "7. waitForFunction delayed setTimeout condition", *passed, *failed);

    // 8. waitForTimeout equivalent (usleep + async Promise setTimeout)
    let ok8 = false;
    * = usleep(15000);
    let pbuf: [128]u8 = undefined;
    const pr = page.evaluate("new Promise(r => setTimeout(() => r('waited'), 20))", &pbuf) catch EvaluateResult{};
    ok8 = !pr.has_exception && std.mem.eql(u8, pr.value_json, "waited");
    checkCase(ok8, "8. waitForTimeout equivalent (sleep + Promise setTimeout)", *passed, *failed);

    browser.close() catch {};
    return SuiteResult{ passed: passed, failed: failed };
}

fn main() {
    test("WaitTask suite (8 cases)", () => {
        const res = runWaitTaskSuite(19612, "/tmp/pptr-cp-19612-solo");
        std.debug.print("[test_waittask] PASS={d} FAIL={d}\n", .{ res.passed, res.failed });
        expect_eq(res.failed, @as(u32, 0));
        expect_eq(res.passed, @as(u32, 8));
    });
}
