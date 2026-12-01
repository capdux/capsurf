import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    BoundingBox,
    BoxModel,
    LaunchOptions,
    WaitForSelectorOptions,
    AccessibilitySnapshotOptions,
    AccessibilitySnapshot,
    ClickOptions,
    TypeOptions,
    ScreenshotOptions,
    EvaluateResult,
    LocatorVisibility,
    LocatorScrollOptions,
    PSelectorParser,
    PSelectorKind,
} from "puppeteer";

fn nowMs(): i64 {
    let ts: std.os.linux.timespec = undefined;
    * = std.os.linux.clock_gettime(.MONOTONIC, &ts);
    return @as(i64, @intCast(ts.sec)) * 1000 + @divTrunc(@as(i64, @intCast(ts.nsec)), 1_000_000);
}

struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
    elapsed_ms: i64 = 0,
}

fn runQueryHandlerSuite(port: u16, data_dir: []const u8): SuiteResult {
    const t0 = nowMs();
    let res = SuiteResult{};

    // Case 1: PSelectorParser
    let p_ok = true;
    const p_text = PSelectorParser.parse("::-p-text(world)");
    if (p_text.is_pure_css || p_text.count == 0 || p_text.segments[0].kind != PSelectorKind.Text) p_ok = false;
    const p_xpath = PSelectorParser.parse("xpath/html/body/section");
    if (p_xpath.is_pure_css || p_xpath.count == 0 || p_xpath.segments[0].kind != PSelectorKind.XPath) p_ok = false;
    const p_aria = PSelectorParser.parse("::-p-aria(world[role=\"button\"])");
    if (!p_aria.has_aria || p_aria.count == 0 || p_aria.segments[0].kind != PSelectorKind.Aria) p_ok = false;
    if (p_ok) { res.passed += 1; } else { res.failed += 1; }

    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: data_dir,
    }) catch {
        res.failed += 1;
        res.elapsed_ms = nowMs() - t0;
        return res;
    };
    defer browser.deinit();

    let page = browser.newPage() catch {
        res.failed += 1;
        res.elapsed_ms = nowMs() - t0;
        return res;
    };

    // Case 2: CSS, Text, XPath, ARIA & waitForSelector
    let ok2 = true;
    page.setContent("<html><body><div id='a'><button id='b' aria-label='world' data-test-id='test-ok'>world</button><section id='s1'>test</section></div></body></html>") catch { ok2 = false; };
    if (ok2) {
        let btn = page.querySelector("div > button") catch { ok2 = false; };
        if (ok2) {
            let ebuf: [256]u8 = undefined;
            const id_res = btn.evaluate("el => el.id", &ebuf) catch EvaluateResult{};
            if (!std.mem.eql(u8, id_res.value_json, "b")) ok2 = false;
            btn.dispose() catch {};
        }
        let xp = page.querySelector("xpath/html/body/div/section") catch { ok2 = false; };
        if (ok2) xp.dispose() catch {};
        const snap = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch { ok2 = false; };
        if (ok2 && snap.count == 0) ok2 = false;
        let ws = page.waitForSelector("#b", WaitForSelectorOptions{ timeout_ms: 2000 }) catch { ok2 = false; };
        if (ok2) ws.dispose() catch {};
    }
    if (ok2) { res.passed += 1; } else { res.failed += 1; }

    browser.close() catch {};
    res.elapsed_ms = nowMs() - t0;
    return res;
}

fn runElementHandleSuite(port: u16, data_dir: []const u8): SuiteResult {
    const t0 = nowMs();
    let res = SuiteResult{};

    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: data_dir,
    }) catch {
        res.failed += 1;
        res.elapsed_ms = nowMs() - t0;
        return res;
    };
    defer browser.deinit();

    let page = browser.newPage() catch {
        res.failed += 1;
        res.elapsed_ms = nowMs() - t0;
        return res;
    };

    let ok = true;
    page.setContent(
        "<html><head><style>body{margin:0}#box{position:absolute;left:10px;top:10px;width:120px;height:40px;}#hidden{display:none;}</style></head>" ++
        "<body><div id='box'>hi</div><div id='hidden'>no</div>" ++
        "<button id='btn' style='width:100px;height:40px;' onclick='window.__c=(window.__c||0)+1'>Click</button>" ++
        "<input id='inp' type='text' /></body></html>",
    ) catch { ok = false; };

    if (ok) {
        let el = page.querySelector("#box") catch { ok = false; };
        if (ok) {
            if (bb := el.boundingBox()) {
                if (bb.width <= 0.0 || bb.height <= 0.0) ok = false;
            } else {
                ok = false;
            }
            if (el.boxModel() == null) ok = false;
            el.dispose() catch {};
        }
        let hid = page.querySelector("#hidden") catch { ok = false; };
        if (ok) {
            if (hid.boundingBox() != null) ok = false;
            hid.dispose() catch {};
        }
        let btn = page.querySelector("#btn") catch { ok = false; };
        if (ok) {
            btn.click(ClickOptions{}) catch { ok = false; };
            const png = btn.screenshot(ScreenshotOptions{ format: "png" }) catch "";
            if (png.len == 0) ok = false;
            btn.dispose() catch {};
        }
        let inp = page.querySelector("#inp") catch { ok = false; };
        if (ok) {
            inp.typeText("CP", TypeOptions{}) catch { ok = false; };
            inp.dispose() catch {};
        }
    }

    if (ok) { res.passed += 1; } else { res.failed += 1; }
    browser.close() catch {};
    res.elapsed_ms = nowMs() - t0;
    return res;
}

fn runLocatorSuite(port: u16, data_dir: []const u8): SuiteResult {
    const t0 = nowMs();
    let res = SuiteResult{};

    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: data_dir,
    }) catch {
        res.failed += 1;
        res.elapsed_ms = nowMs() - t0;
        return res;
    };
    defer browser.deinit();

    let page = browser.newPage() catch {
        res.failed += 1;
        res.elapsed_ms = nowMs() - t0;
        return res;
    };

    let ok = true;
    page.setContent(
        "<html><body style='margin:0'>" ++
        "<button id='loc-btn' data-done='clicked' style='width:100px;height:40px;' onclick='this.innerText=this.dataset.done'>test</button>" ++
        "<input id='loc-inp' type='text' />" ++
        "<div id='loc-scroll' style='width:100px;height:100px;overflow:scroll'><div style='width:400px;height:400px'>s</div></div>" ++
        "</body></html>",
    ) catch { ok = false; };

    if (ok) {
        let init_dom = page.querySelector("body") catch { ok = false; };
        if (ok) init_dom.dispose() catch {};
    }
    if (ok) {
        let ebuf: [256]u8 = undefined;
        let btn_loc = page.locator("#loc-btn");
        btn_loc.click(ClickOptions{}) catch { ok = false; };
        const r_btn = page.evaluate("document.getElementById('loc-btn').innerText", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, r_btn.value_json, "clicked")) ok = false;

        let inp_loc = page.locator("#loc-inp");
        inp_loc.fill("hello-locator") catch { ok = false; };
        const r_inp = page.evaluate("document.getElementById('loc-inp').value", &ebuf) catch EvaluateResult{};
        if (!std.mem.eql(u8, r_inp.value_json, "hello-locator")) ok = false;

        let scr_loc = page.locator("#loc-scroll");
        scr_loc.scroll(LocatorScrollOptions{ scroll_top: 40.0, scroll_left: 15.0 }) catch { ok = false; };
    }

    if (ok) { res.passed += 1; } else { res.failed += 1; }
    browser.close() catch {};
    res.elapsed_ms = nowMs() - t0;
    return res;
}

fn workerQueryHandler(out: *SuiteResult) {
    out.* = runQueryHandlerSuite(19426, "/tmp/pptr-cp-19426");
}

fn workerElementHandle(out: *SuiteResult) {
    out.* = runElementHandleSuite(19427, "/tmp/pptr-cp-19427");
}

fn workerLocator(out: *SuiteResult) {
    out.* = runLocatorSuite(19428, "/tmp/pptr-cp-19428");
}

fn runBench() {
    std.debug.print("=== CapSurf Puppeteer CP Suite B: Sequential vs Parallel (std.Thread) ===\n", .{});

    // 1. Sequential
    const seq_t0 = nowMs();
    const s_qh = runQueryHandlerSuite(19423, "/tmp/pptr-cp-19423");
    const s_eh = runElementHandleSuite(19424, "/tmp/pptr-cp-19424");
    const s_loc = runLocatorSuite(19425, "/tmp/pptr-cp-19425");
    const seq_total = nowMs() - seq_t0;
    std.debug.print("[Sequential] total={d}ms | QH={d}ms ({d}P/{d}F) | EH={d}ms ({d}P/{d}F) | LOC={d}ms ({d}P/{d}F)\n", .{
        seq_total,
        s_qh.elapsed_ms, s_qh.passed, s_qh.failed,
        s_eh.elapsed_ms, s_eh.passed, s_eh.failed,
        s_loc.elapsed_ms, s_loc.passed, s_loc.failed,
    });

    // 2. Parallel (std.Thread.spawn x 3)
    let p_qh = SuiteResult{};
    let p_eh = SuiteResult{};
    let p_loc = SuiteResult{};

    const par_t0 = nowMs();
    let t1 = std.Thread.spawn(.{}, workerQueryHandler, .{&p_qh}) catch |e| {
        std.debug.print("spawn t1 failed: {any}\n", .{e});
        return;
    };
    let t2 = std.Thread.spawn(.{}, workerElementHandle, .{&p_eh}) catch |e| {
        std.debug.print("spawn t2 failed: {any}\n", .{e});
        return;
    };
    let t3 = std.Thread.spawn(.{}, workerLocator, .{&p_loc}) catch |e| {
        std.debug.print("spawn t3 failed: {any}\n", .{e});
        return;
    };
    t1.join();
    t2.join();
    t3.join();
    const par_total = nowMs() - par_t0;

    std.debug.print("[Parallel 3x std.Thread] total={d}ms | QH={d}ms ({d}P/{d}F) | EH={d}ms ({d}P/{d}F) | LOC={d}ms ({d}P/{d}F)\n", .{
        par_total,
        p_qh.elapsed_ms, p_qh.passed, p_qh.failed,
        p_eh.elapsed_ms, p_eh.passed, p_eh.failed,
        p_loc.elapsed_ms, p_loc.passed, p_loc.failed,
    });
}

pub fn main() {
    runBench();
}
