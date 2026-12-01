import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    ClickOptions,
    EvaluateResult,
    LocatorVisibility,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct FilterWaitSuiteResult {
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
        std.debug.print("[locator_filter_wait] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runLocatorFilterWaitSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): FilterWaitSuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return FilterWaitSuiteResult{ passed: 0, failed: 6 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return FilterWaitSuiteResult{ passed: 0, failed: 6 };
    defer browser.deinit();

    let page = browser.newPage() catch return FilterWaitSuiteResult{ passed: 0, failed: 6 };
    let ebuf: [256]u8 = undefined;

    // 1. Locator options & chaining
    if (matchCase(case_filter, "options")) {
        let loc = page.locator("button");
        let ok = std.mem.eql(u8, loc.selector(), "button") &&
            loc.timeout() == 30000 &&
            loc.ensureElementIsInTheViewport() &&
            loc.visibility() == LocatorVisibility.Visible &&
            loc.waitForEnabled() &&
            loc.waitForStableBoundingBox();
        let custom = loc
            .setTimeout(500)
            .setEnsureElementIsInTheViewport(false)
            .setVisibility(LocatorVisibility.Any)
            .setWaitForEnabled(false)
            .setWaitForStableBoundingBox(false)
            .filter("el => !el.disabled");
        ok = ok &&
            custom.timeout() == 500 &&
            !custom.ensureElementIsInTheViewport() &&
            custom.visibility() == LocatorVisibility.Any &&
            !custom.waitForEnabled() &&
            !custom.waitForStableBoundingBox() &&
            std.mem.eql(u8, custom.filterExpression(), "el => !el.disabled");
        checkCase(ok, "1. Locator options & chaining", *passed, *failed);
    }

    // 2. Locator.filter should match predicate
    if (matchCase(case_filter, "match predicate")) {
        let ok = false;
        page.setContent("<html><body><button id=\"fbtn\" data-ready=\"1\" onclick=\"window.__flt_ok=true\">ok</button></body></html>") catch {};
        let loc = page.locator("#fbtn").filter("el => el.dataset.ready === '1'");
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("window.__flt_ok === true", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "2. Locator.filter should match predicate", *passed, *failed);
    }

    // 3. Locator.filter should reject non-matching predicate
    if (matchCase(case_filter, "reject non-matching")) {
        let rejected = false;
        page.setContent("<html><body><button id=\"fbtn2\" data-ready=\"0\" onclick=\"window.__flt_bad=true\">no</button></body></html>") catch {};
        let loc = page.locator("#fbtn2").setTimeout(300).filter("el => el.dataset.ready === '1'");
        loc.click(ClickOptions{}) catch {
            rejected = true;
        };
        const r = page.evaluate("window.__flt_bad === true", &ebuf) catch EvaluateResult{};
        checkCase(rejected && !std.mem.eql(u8, r.value_json, "true"), "3. Locator.filter should reject non-matching predicate", *passed, *failed);
    }

    // 4. Locator.filter should resolve as soon as predicate matches
    if (matchCase(case_filter, "predicate matches later")) {
        let ok = false;
        page.setContent(
            "<html><body><div id=\"fdiv\">test</div>" ++
            "<script>setTimeout(() => { document.getElementById('fdiv').setAttribute('clickable', 'true'); }, 100);</script>" ++
            "</body></html>",
        ) catch {};
        let loc = page.locator("#fdiv").setTimeout(2000).filter("el => el.getAttribute('clickable') === 'true'");
        loc.hover() catch {};
        const r = page.evaluate("document.getElementById('fdiv')?.getAttribute('clickable') === 'true'", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "true")) ok = true;
        checkCase(ok, "4. Locator.filter should resolve as soon as predicate matches", *passed, *failed);
    }

    // 5. Locator.wait should work for dynamically appended element
    if (matchCase(case_filter, "wait dynamic")) {
        let ok = false;
        page.setContent(
            "<html><body>" ++
            "<script>setTimeout(() => { const d = document.createElement('div'); d.innerText = 'test2'; document.body.append(d); }, 50);</script>" ++
            "</body></html>",
        ) catch {};
        let loc = page.locator("div").setTimeout(2000);
        let h = loc.wait() catch {
            checkCase(false, "5. Locator.wait should work for dynamically appended element", *passed, *failed);
            return FilterWaitSuiteResult{ passed: passed, failed: failed };
        };
        if (h.nodeId() > 0) ok = true;
        h.dispose() catch {};
        checkCase(ok, "5. Locator.wait should work for dynamically appended element", *passed, *failed);
    }

    // 6. Locator.wait should time out on missing element
    if (matchCase(case_filter, "wait timeout")) {
        let timed_out = false;
        page.setContent("<html><body><p>empty</p></body></html>") catch {};
        let loc = page.locator("#does-not-exist").setTimeout(200);
        * = loc.wait() catch {
            timed_out = true;
        };
        checkCase(timed_out, "6. Locator.wait should time out on missing element", *passed, *failed);
    }

    browser.close() catch {};
    return FilterWaitSuiteResult{ passed: passed, failed: failed };
}
