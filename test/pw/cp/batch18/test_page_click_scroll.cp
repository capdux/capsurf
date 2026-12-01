import { chromium, Browser, Page, LaunchOptions, GotoOptions, ClickOptions, ActionabilityOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_click_scroll] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_click_scroll] FAIL: {s}\n", .{name});
    }
}

fn evalTrue(page: *Page, expr: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, "true") != null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_click_scroll] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let btn_buf: [128]u8 = undefined;
    const btn_url = std.fmt.bufPrint(&btn_buf, "http://127.0.0.1:{d}/input/button.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_click_scroll] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_click_scroll] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should not hit scroll bar
    if (shouldRunCase(case_filter, "should not hit scroll bar")) {
        page.setContent("<style>.categories { width: 180px; display: flex; overflow-x: scroll; } button { flex: none; height: 28px; }</style><div class=\"categories\"><button>One</button><button>Two</button><button>Three</button><button onclick=\"window._story=true\">Story</button><button>More</button><button>Items</button><button>Here</button></div>") catch {};
        let ok = true;
        page.clickWithOptions("text=Story", ClickOptions{ timeout_ms: 2000 }) catch {
            ok = false;
        };
        checkCase(&passed, &failed, "should not hit scroll bar", ok && evalTrue(page, "window._story === true"));
    }

    // 2. should scroll into view display:contents
    if (shouldRunCase(case_filter, "should scroll into view display:contents")) {
        page.setContent("<div style=\"background:red;height:2000px\">filler</div><div>Example text, and button here:<button style=\"display: contents\" onclick=\"window._clicked=true;\">click me</button></div>") catch {};
        let ok = true;
        page.clickWithOptions("text=click me", ClickOptions{ timeout_ms: 5000 }) catch {
            ok = false;
        };
        checkCase(&passed, &failed, "should scroll into view display:contents", ok && evalTrue(page, "window._clicked === true"));
    }

    // 3. should scroll into view display:contents with a child
    if (shouldRunCase(case_filter, "should scroll into view display:contents with a child")) {
        page.setContent("<div style=\"background:red;height:2000px\">filler</div>Example text, and button here:<button style=\"display: contents\" onclick=\"window._clicked=true;\"><div>click me</div></button>") catch {};
        let ok = true;
        page.clickWithOptions("text=click me", ClickOptions{ timeout_ms: 5000 }) catch {
            ok = false;
        };
        checkCase(&passed, &failed, "should scroll into view display:contents with a child", ok && evalTrue(page, "window._clicked === true"));
    }

    // 4. should scroll into view display:contents with position
    if (shouldRunCase(case_filter, "should scroll into view display:contents with position")) {
        page.setContent("<div style=\"background:red;height:2000px\">filler</div><div>Example text, and button here:<button style=\"display: contents\" onclick=\"window._clicked=true;\">click me</button></div>") catch {};
        let ok = true;
        * = page.locator("text=click me").clickWithOptions(ActionabilityOptions{
            position_x: 5.0,
            position_y: 5.0,
            timeout_ms: 5000,
        }) catch {
            ok = false;
        };
        checkCase(&passed, &failed, "should scroll into view display:contents with position", ok && evalTrue(page, "window._clicked === true"));
    }

    // 5. should not crash when force-clicking hidden input
    if (shouldRunCase(case_filter, "should not crash when force-clicking hidden input")) {
        page.setContent("<input type=hidden>") catch {};
        let threw = false;
        * = page.locator("input").clickWithOptions(ActionabilityOptions{
            force: true,
            timeout_ms: 2000,
        }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should not crash when force-clicking hidden input", threw);
    }

    // 6. should scroll into view span element
    if (shouldRunCase(case_filter, "should scroll into view span element")) {
        page.setContent("<div id=big style=\"height: 10000px;\"></div><span id=small>foo</span>") catch {};
        page.locator("#small").scrollIntoViewIfNeeded() catch {};
        const ok = evalTrue(page, "window.scrollY > 9000");
        checkCase(&passed, &failed, "should scroll into view span element", ok);
    }

    // 7. should scroll into view element in iframe
    if (shouldRunCase(case_filter, "should scroll into view element in iframe")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let html_buf: [512]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<div id=big style=\"height: 10000px;\"></div><iframe src=\"{s}\"></iframe>", .{btn_url}) catch "";
        page.setContent(html) catch {};
        let ok = true;
        page.frameLocator("iframe").locator("button").click() catch {
            ok = false;
        };
        checkCase(&passed, &failed, "should scroll into view element in iframe", ok);
    }

    // 8. should not scroll the page when scroll is "none"
    if (shouldRunCase(case_filter, "should not scroll the page when scroll is \"none\"")) {
        page.setContent("<div style=\"height: 2000px;\"></div><button onclick=\"window._clicked=true\">click me</button>") catch {};
        let threw = false;
        * = page.locator("button").clickWithOptions(ActionabilityOptions{
            scroll_into_view: false,
            timeout_ms: 2000,
        }) catch {
            threw = true;
        };
        const not_clicked = evalTrue(page, "!window._clicked");
        const scroll_zero = evalTrue(page, "window.scrollY === 0");
        checkCase(&passed, &failed, "should not scroll the page when scroll is \"none\"", threw && not_clicked && scroll_zero);
    }

    // 9. should click in-viewport element when scroll is "none"
    if (shouldRunCase(case_filter, "should click in-viewport element when scroll is \"none\"")) {
        page.setContent("<button onclick=\"window._clicked=true\">click me</button><div style=\"height: 2000px;\"></div>") catch {};
        let ok = true;
        * = page.locator("button").clickWithOptions(ActionabilityOptions{
            scroll_into_view: false,
            timeout_ms: 2000,
        }) catch {
            ok = false;
        };
        const clicked = evalTrue(page, "window._clicked === true");
        const scroll_zero = evalTrue(page, "window.scrollY === 0");
        checkCase(&passed, &failed, "should click in-viewport element when scroll is \"none\"", ok && clicked && scroll_zero);
    }

    // 10. should not scroll nested container when scroll is "none"
    if (shouldRunCase(case_filter, "should not scroll nested container when scroll is \"none\"")) {
        page.setContent("<div style=\"height: 100px; width: 100px; overflow-y: scroll;\"><div style=\"height: 50px;\">A</div><div style=\"height: 50px;\">B</div><button style=\"height: 50px; width: 100px;\" onclick=\"window._clicked=true\">C</button></div>") catch {};
        let threw = false;
        * = page.locator("button").clickWithOptions(ActionabilityOptions{
            scroll_into_view: false,
            timeout_ms: 2000,
        }) catch {
            threw = true;
        };
        const not_clicked = evalTrue(page, "!window._clicked");
        let ok2 = true;
        * = page.locator("button").clickWithOptions(ActionabilityOptions{
            timeout_ms: 2000,
        }) catch {
            ok2 = false;
        };
        const clicked = evalTrue(page, "window._clicked === true");
        checkCase(&passed, &failed, "should not scroll nested container when scroll is \"none\"", threw && not_clicked && ok2 && clicked);
    }

    // 11. should not scroll on hover when scroll is "none"
    if (shouldRunCase(case_filter, "should not scroll on hover when scroll is \"none\"")) {
        page.setContent("<div style='height:2000px'></div><button style='margin-top:20px'>Hover</button>") catch {};
        let threw = false;
        page.locator("button").hoverWithOptions(ActionabilityOptions{
            scroll_into_view: false,
            timeout_ms: 200,
        }) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should not scroll on hover when scroll is \"none\"", threw);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
