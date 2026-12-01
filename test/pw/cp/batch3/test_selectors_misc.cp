import { chromium, Browser, Page, LaunchOptions, LocatorOptions } from "playwright";

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[selectors_misc] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[selectors_misc] FAIL: {s}\n", .{name});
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
        std.debug.print("[selectors_misc] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[selectors_misc] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. text= selector
    {
        let ok = false;
        page.setContent("<div>yo</div><div>ya</div>") catch {};
        let loc = page.locator("text=ya");
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "ya");
        }
        checkCase(&passed, &failed, "1. text=ya via locator.textContent", ok);
    }

    // 2. text= count
    {
        let ok = false;
        page.setContent("<div>yo</div><div>yo two</div><div>other</div>") catch {};
        let loc = page.locator("text=yo");
        const c = loc.count() catch 0;
        ok = (c >= 2);
        checkCase(&passed, &failed, "2. text=yo via locator.count", ok);
    }

    // 3. page.getByText
    {
        let ok = false;
        page.setContent("<div> ye </div><div>ye</div>") catch {};
        let loc = page.getByText("ye", true).first();
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, " ye ");
        }
        checkCase(&passed, &failed, "3. getByText exact first", ok);
    }

    // 4. css= prefix selector with > combinator
    {
        let ok = false;
        page.setContent("<div foo='bar'><span>inner</span></div>") catch {};
        let loc = page.locator("css=div[foo=\"bar\"] > span");
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "inner");
        }
        checkCase(&passed, &failed, "4. css=div[foo=bar] > span", ok);
    }

    // 5. standard CSS combinator without css= prefix
    {
        let ok = false;
        page.setContent("<div foo='bar'><span>inner2</span></div>") catch {};
        let loc = page.locator("div[foo='bar'] > span");
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "inner2");
        }
        checkCase(&passed, &failed, "5. plain CSS div[foo=bar] > span", ok);
    }

    // 6. :has-text pseudo-class
    {
        let ok = false;
        page.setContent("<div>alpha</div><div>target beta</div>") catch {};
        let loc = page.locator("div:has-text('target')");
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "target beta");
        }
        checkCase(&passed, &failed, "6. :has-text pseudo-class", ok);
    }

    // 7. locator.filter(has_text)
    {
        let ok = false;
        page.setContent("<div>alpha</div><div>target gamma</div>") catch {};
        let loc = page.locator("div").filter(LocatorOptions{ has_text: "target" });
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "target gamma");
        }
        checkCase(&passed, &failed, "7. locator.filter(has_text)", ok);
    }

    // 8. :nth-match pseudo-class
    {
        let ok = false;
        page.setContent("<div>first</div><div>second</div><div>third</div>") catch {};
        let loc = page.locator(":nth-match(div, 2)");
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "second");
        }
        checkCase(&passed, &failed, "8. :nth-match(div, 2)", ok);
    }

    // 9. locator.nth(1)
    {
        let ok = false;
        page.setContent("<div>first</div><div>second</div><div>third</div>") catch {};
        let loc = page.locator("div").nth(1);
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "second");
        }
        checkCase(&passed, &failed, "9. locator.nth(1)", ok);
    }

    // 10. >> chaining
    {
        let ok = false;
        page.setContent("<section><div><span>chained</span></div></section>") catch {};
        let loc = page.locator("section >> div >> span");
        if (txt := loc.textContent(alloc) catch null) {
            defer alloc.free(txt);
            ok = std.mem.eql(u8, txt, "chained");
        }
        checkCase(&passed, &failed, "10. >> selector chaining", ok);
    }

    std.debug.print("[selectors_misc] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
