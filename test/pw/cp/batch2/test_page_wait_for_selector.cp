import { chromium, Browser, Page, Locator, LaunchOptions, WaitForOptions, WaitForState } from "playwright";

const _keep_locator_type = @sizeOf(Locator);

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_wait_for_selector] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_wait_for_selector] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_wait_for_selector] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_wait_for_selector] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should immediately resolve if node exists (attached)
    {
        let ok = true;
        page.setContent("<div id='d1'>hello</div>") catch { ok = false; };
        const loc = page.waitForSelector("#d1", WaitForOptions{
            state: WaitForState.Attached,
            timeout_ms: 2000,
        }) catch {
            ok = false;
            return false;
        };
        * = loc;
        checkCase(&passed, &failed, "1. should immediately resolve if node exists (attached)", ok);
    }

    // 2. should fail/timeout if selector does not exist (attached)
    {
        let ok = true;
        page.setContent("<div></div>") catch { ok = false; };
        let timed_out = false;
        * = page.waitForSelector(".nonexistent", WaitForOptions{
            state: WaitForState.Attached,
            timeout_ms: 150,
        }) catch { timed_out = true; };
        if (!timed_out) ok = false;
        checkCase(&passed, &failed, "2. should timeout if selector does not exist", ok);
    }

    // 3. should reject hidden element when waiting for visible
    {
        let ok = true;
        page.setContent("<div id='hid' style='display:none'>hidden</div>") catch { ok = false; };
        let timed_out = false;
        * = page.waitForSelector("#hid", WaitForOptions{
            state: WaitForState.Visible,
            timeout_ms: 150,
        }) catch { timed_out = true; };
        if (!timed_out) ok = false;
        checkCase(&passed, &failed, "3. should timeout on display:none when state=Visible", ok);
    }

    // 4. should resolve when node becomes visible
    {
        let ok = true;
        page.setContent("<div id='d2' style='display:none'>vis</div><script>setTimeout(() => { document.getElementById('d2').style.display = 'block'; }, 30);</script>") catch { ok = false; };
        * = page.waitForSelector("#d2", WaitForOptions{
            state: WaitForState.Visible,
            timeout_ms: 2000,
        }) catch { ok = false; };
        checkCase(&passed, &failed, "4. should resolve when node becomes visible", ok);
    }

    // 5. should resolve when node becomes hidden
    {
        let ok = true;
        page.setContent("<div id='d3'>vis</div><script>setTimeout(() => { document.getElementById('d3').style.display = 'none'; }, 30);</script>") catch { ok = false; };
        * = page.waitForSelector("#d3", WaitForOptions{
            state: WaitForState.Hidden,
            timeout_ms: 2000,
        }) catch { ok = false; };
        checkCase(&passed, &failed, "5. should resolve when node becomes hidden", ok);
    }

    // 6. should resolve when node becomes detached
    {
        let ok = true;
        page.setContent("<div id='d4'>det</div><script>setTimeout(() => { document.getElementById('d4').remove(); }, 30);</script>") catch { ok = false; };
        * = page.waitForSelector("#d4", WaitForOptions{
            state: WaitForState.Detached,
            timeout_ms: 2000,
        }) catch { ok = false; };
        checkCase(&passed, &failed, "6. should resolve when node becomes detached", ok);
    }

    // 7. should resolve when node is added through innerHTML
    {
        let ok = true;
        page.setContent("<div id='host'></div><script>setTimeout(() => { document.getElementById('host').innerHTML = '<span class=inner>ok</span>'; }, 30);</script>") catch { ok = false; };
        * = page.waitForSelector(".inner", WaitForOptions{
            state: WaitForState.Attached,
            timeout_ms: 2000,
        }) catch { ok = false; };
        checkCase(&passed, &failed, "7. should resolve when node added through innerHTML", ok);
    }

    std.debug.print("[page_wait_for_selector] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
