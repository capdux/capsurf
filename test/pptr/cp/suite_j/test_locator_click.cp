import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    GoToOptions,
    ClickOptions,
    EvaluateResult,
    LocatorVisibility,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct ClickSuiteResult {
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
        std.debug.print("[locator_click] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runLocatorClickSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): ClickSuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return ClickSuiteResult{ passed: 0, failed: 10 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return ClickSuiteResult{ passed: 0, failed: 10 };
    defer browser.deinit();

    let page = browser.newPage() catch return ClickSuiteResult{ passed: 0, failed: 10 };
    let ebuf: [256]u8 = undefined;

    // 1. Locator should work with a frame
    if (matchCase(case_filter, "frame")) {
        let ok = false;
        page.setContent("<html><body><button onclick=\"this.innerText='clicked'\">test</button></body></html>") catch {};
        let mf = page.mainFrame();
        let loc = mf.locator("button");
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "1. Locator should work with a frame", *passed, *failed);
    }

    // 2. Locator should work without preconditions
    if (matchCase(case_filter, "without preconditions")) {
        let ok = false;
        page.setContent("<html><body><button onclick=\"this.innerText='clicked'\">test</button></body></html>") catch {};
        let loc = page
            .locator("button")
            .setEnsureElementIsInTheViewport(false)
            .setTimeout(0)
            .setVisibility(LocatorVisibility.Any)
            .setWaitForEnabled(false)
            .setWaitForStableBoundingBox(false);
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "2. Locator should work without preconditions", *passed, *failed);
    }

    // 3. Locator.click should work
    if (matchCase(case_filter, "Locator.click should work")) {
        let ok = false;
        page.setContent("<html><body><button onclick=\"this.innerText='clicked'\">test</button></body></html>") catch {};
        let loc = page.locator("button");
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "3. Locator.click should work", *passed, *failed);
    }

    // 4. Locator.click should work for multiple selectors
    if (matchCase(case_filter, "multiple selectors")) {
        let ok = false;
        page.setContent("<html><body><button id='mbtn' onclick=\"this.innerText='clicked'\">test</button></body></html>") catch {};
        let loc = page.locator("::-p-text(test), ::-p-xpath(/button)");
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.getElementById('mbtn')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "4. Locator.click should work for multiple selectors", *passed, *failed);
    }

    // 5. Locator.click should work if the element is out of viewport
    if (matchCase(case_filter, "out of viewport")) {
        let ok = false;
        page.setContent("<html><body><button style=\"margin-top:600px;\" onclick=\"this.innerText='clicked'\">test</button></body></html>") catch {};
        let loc = page.locator("button");
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "5. Locator.click should work if the element is out of viewport", *passed, *failed);
    }

    // 6. Locator.click should work if the element becomes visible later
    if (matchCase(case_filter, "becomes visible later")) {
        let ok = false;
        page.setContent(
            "<html><body>" ++
            "<button style=\"display:none;\" onclick=\"this.innerText='clicked'\">test</button>" ++
            "<script>setTimeout(() => { document.querySelector('button').style.display = 'block'; }, 100);</script>" ++
            "</body></html>",
        ) catch {};
        let loc = page.locator("button").setTimeout(2000);
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "6. Locator.click should work if element becomes visible later", *passed, *failed);
    }

    // 7. Locator.click should work if the element becomes enabled later
    if (matchCase(case_filter, "becomes enabled later")) {
        let ok = false;
        page.setContent(
            "<html><body>" ++
            "<button disabled onclick=\"this.innerText='clicked'\">test</button>" ++
            "<script>setTimeout(() => { document.querySelector('button').disabled = false; }, 100);</script>" ++
            "</body></html>",
        ) catch {};
        let loc = page.locator("button").setTimeout(2000);
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "7. Locator.click should work if element becomes enabled later", *passed, *failed);
    }

    // 8. Locator.click should work if multiple conditions are satisfied later
    if (matchCase(case_filter, "multiple conditions")) {
        let ok = false;
        page.setContent(
            "<html><body>" ++
            "<button style=\"margin-top:600px;display:none;\" disabled onclick=\"this.innerText='clicked'\">test</button>" ++
            "<script>setTimeout(() => { const b = document.querySelector('button'); b.disabled = false; b.style.display = 'block'; }, 100);</script>" ++
            "</body></html>",
        ) catch {};
        let loc = page.locator("button").setTimeout(2000);
        loc.click(ClickOptions{}) catch {};
        const r = page.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
        if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        checkCase(ok, "8. Locator.click should work if multiple conditions satisfied later", *passed, *failed);
    }

    // 9. Locator.click should time out when element stays hidden
    if (matchCase(case_filter, "time out")) {
        let timed_out = false;
        page.setContent("<html><body><button style=\"display:none;\" onclick=\"this.innerText='clicked'\">test</button></body></html>") catch {};
        let loc = page.locator("button").setTimeout(300);
        loc.click(ClickOptions{}) catch {
            timed_out = true;
        };
        checkCase(timed_out, "9. Locator.click should time out when hidden", *passed, *failed);
    }

    // 10. Locator.click should work with an iframe
    if (matchCase(case_filter, "iframe")) {
        let ok = false;
        let url_buf: [128]u8 = undefined;
        const iframe_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/iframe-host.html", .{http_port}) catch "";
        page.goto(iframe_url, GoToOptions{}) catch {};
        const frames = page.frames();
        if (frames.len >= 2) {
            let child_frame = frames[1];
            let floc = child_frame.locator("button");
            floc.click(ClickOptions{}) catch {};
            const r = child_frame.evaluate("document.querySelector('button')?.innerText", &ebuf) catch EvaluateResult{};
            if (std.mem.eql(u8, r.value_json, "clicked")) ok = true;
        }
        checkCase(ok, "10. Locator.click should work with an iframe", *passed, *failed);
    }

    browser.close() catch {};
    return ClickSuiteResult{ passed: passed, failed: failed };
}
