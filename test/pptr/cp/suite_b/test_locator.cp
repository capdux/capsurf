import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    LaunchOptions,
    ClickOptions,
    EvaluateResult,
    LocatorVisibility,
    LocatorScrollOptions,
} from "puppeteer";

fn launchTestBrowser(alloc: std.mem.Allocator): Browser! {
    return Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: 19422,
        user_data_dir: "/tmp/pptr-cp-19422",
    });
}

fn testLocatorOptions(page: *Page): bool {
    let loc = page.locator("button");
    if (!std.mem.eql(u8, loc.selector(), "button")) return false;
    if (loc.timeout() != 30000) return false;
    if (!loc.ensureElementIsInTheViewport()) return false;
    if (loc.visibility() != LocatorVisibility.Visible) return false;
    if (!loc.waitForEnabled()) return false;
    if (!loc.waitForStableBoundingBox()) return false;

    let custom = loc
        .setTimeout(500)
        .setEnsureElementIsInTheViewport(false)
        .setVisibility(LocatorVisibility.Any)
        .setWaitForEnabled(false)
        .setWaitForStableBoundingBox(false)
        .filter("el => !el.disabled");

    if (custom.timeout() != 500) return false;
    if (custom.ensureElementIsInTheViewport()) return false;
    if (custom.visibility() != LocatorVisibility.Any) return false;
    if (custom.waitForEnabled()) return false;
    if (custom.waitForStableBoundingBox()) return false;
    if (!std.mem.eql(u8, custom.filterExpression(), "el => !el.disabled")) return false;
    return true;
}

fn testLocatorActions(page: *Page): bool {
    page.setContent(
        "<html><body style='margin:0'>" ++
        "<button id='loc-btn' data-done='clicked' style='width:100px;height:40px;' onclick='this.innerText=this.dataset.done'>test</button>" ++
        "<div id='loc-hov' style='width:100px;height:40px;' onmouseover='window.__loc_hovered=true'>hover</div>" ++
        "<input id='loc-inp' type='text' oninput='window.__loc_input=true' onchange='window.__loc_change=true' />" ++
        "<input id='loc-prefill' type='text' value='old-val' />" ++
        "<textarea id='loc-ta'></textarea>" ++
        "<div id='loc-scroll' style='width:100px;height:100px;overflow:scroll'><div style='width:500px;height:500px'>scroll</div></div>" ++
        "<button id='loc-flt' data-ready='1' onclick='window.__loc_flt=true'>filtered</button>" ++
        "<div style='margin-top:1200px'><button id='out-btn' onclick='window.__loc_out=true'>out</button></div>" ++
        "</body></html>",
    ) catch return false;

    let init_dom = page.querySelector("body") catch return false;
    init_dom.dispose() catch {};

    let ebuf: [256]u8 = undefined;

    // 1. Locator.click
    let btn_loc = page.locator("#loc-btn");
    btn_loc.click(ClickOptions{}) catch |e| {
        std.debug.print("Locator.click failed: {any}\n", .{e});
        return false;
    };
    const r_btn = page.evaluate("document.getElementById('loc-btn').innerText", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_btn.value_json, "clicked")) {
        std.debug.print("Locator.click innerText mismatch: {s}\n", .{r_btn.value_json});
        return false;
    }

    // 2. Locator.click out of viewport
    let out_loc = page.locator("#out-btn");
    out_loc.click(ClickOptions{}) catch {
        std.debug.print("Locator.click out-of-viewport failed\n", .{});
        return false;
    };
    const r_out = page.evaluate("window.__loc_out === true", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_out.value_json, "true")) {
        std.debug.print("Locator.click out-of-viewport mismatch: {s}\n", .{r_out.value_json});
        return false;
    }

    // 3. Locator.hover
    let hov_loc = page.locator("#loc-hov");
    hov_loc.hover() catch {
        std.debug.print("Locator.hover failed\n", .{});
        return false;
    };
    const r_hov = page.evaluate("window.__loc_hovered === true", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_hov.value_json, "true")) {
        std.debug.print("Locator.hover mismatch: {s}\n", .{r_hov.value_json});
        return false;
    }

    // 4. Locator.fill (input + events, pre-filled override, textarea)
    let inp_loc = page.locator("#loc-inp");
    inp_loc.fill("hello-locator") catch {
        std.debug.print("Locator.fill input failed\n", .{});
        return false;
    };
    const r_inp = page.evaluate("document.getElementById('loc-inp').value", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_inp.value_json, "hello-locator")) {
        std.debug.print("Locator.fill input mismatch: {s}\n", .{r_inp.value_json});
        return false;
    }
    const r_ev = page.evaluate("window.__loc_input === true && window.__loc_change === true", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_ev.value_json, "true")) {
        std.debug.print("Locator.fill events mismatch: {s}\n", .{r_ev.value_json});
        return false;
    }

    let pre_loc = page.locator("#loc-prefill");
    pre_loc.fill("new-val") catch return false;
    const r_pre = page.evaluate("document.getElementById('loc-prefill').value", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_pre.value_json, "new-val")) {
        std.debug.print("Locator.fill prefill mismatch: {s}\n", .{r_pre.value_json});
        return false;
    }

    let ta_loc = page.locator("#loc-ta");
    ta_loc.fill("textarea-val") catch return false;
    const r_ta = page.evaluate("document.getElementById('loc-ta').value", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_ta.value_json, "textarea-val")) {
        std.debug.print("Locator.fill textarea mismatch: {s}\n", .{r_ta.value_json});
        return false;
    }

    // 5. Locator.scroll
    let scr_loc = page.locator("#loc-scroll");
    scr_loc.scroll(LocatorScrollOptions{ scroll_top: 50.0, scroll_left: 20.0 }) catch {
        std.debug.print("Locator.scroll failed\n", .{});
        return false;
    };
    const r_scr = page.evaluate("document.getElementById('loc-scroll').scrollTop + ',' + document.getElementById('loc-scroll').scrollLeft", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_scr.value_json, "50,20")) {
        std.debug.print("Locator.scroll mismatch: {s}\n", .{r_scr.value_json});
        return false;
    }

    // 6. Locator.filter + click
    let flt_loc = page.locator("#loc-flt").filter("el => el.dataset.ready === '1'");
    flt_loc.click(ClickOptions{}) catch {
        std.debug.print("Locator.filter click failed\n", .{});
        return false;
    };
    const r_flt = page.evaluate("window.__loc_flt === true", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_flt.value_json, "true")) {
        std.debug.print("Locator.filter mismatch: {s}\n", .{r_flt.value_json});
        return false;
    }

    // 7. Locator.wait + missing element error
    let wait_loc = page.locator("#loc-btn");
    let waited = wait_loc.wait() catch {
        std.debug.print("Locator.wait failed\n", .{});
        return false;
    };
    if (waited.nodeId() <= 0) {
        waited.dispose() catch {};
        return false;
    }
    waited.dispose() catch {};

    let missing_ok = false;
    let miss_loc = page.locator("#does-not-exist").setTimeout(200);
    * = miss_loc.wait() catch {
        missing_ok = true;
    };
    if (!missing_ok) {
        std.debug.print("expected error for missing locator\n", .{});
        return false;
    }

    return true;
}

fn main() {
    test("Locator options, click, hover, fill, scroll, filter, wait", () => {
        let gpa: std.heap.DebugAllocator(.{}) = .init;
        defer * = gpa.deinit();
        const alloc: std.mem.Allocator = gpa.allocator();

        let browser = launchTestBrowser(alloc) catch {
            expect_eq(false, true);
            return;
        };
        defer browser.deinit();

        let page = browser.newPage() catch {
            expect_eq(false, true);
            return;
        };

        expect_eq(testLocatorOptions(page), true);
        expect_eq(testLocatorActions(page), true);

        browser.close() catch {};
    });
}
