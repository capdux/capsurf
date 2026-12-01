import { test, expect_eq } from "cap:test";
import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    BoundingBox,
    BoxModel,
    LaunchOptions,
    ClickOptions,
    TypeOptions,
    ScreenshotOptions,
    EvaluateResult,
} from "puppeteer";

fn launchTestBrowser(alloc: std.mem.Allocator): Browser! {
    return Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: 19421,
        user_data_dir: "/tmp/pptr-cp-19421",
    });
}

fn testBoundingBoxAndBoxModel(page: *Page): bool {
    page.setContent(
        "<html><head><style>body{margin:0}#box{position:absolute;left:100px;top:100px;width:200px;height:100px;padding:10px;border:5px solid green;margin:12px;}#hidden{display:none;}</style></head>" ++
        "<body><div id='box'>hello</div><div id='hidden'>hi</div>" ++
        "<svg width='500' height='500'><rect id='theRect' x='30' y='50' width='200' height='300'></rect></svg>" ++
        "</body></html>",
    ) catch return false;

    // 1. boundingBox on positioned element
    let el = page.querySelector("#box") catch return false;
    if (bb := el.boundingBox()) {
        if (bb.width <= 0.0 || bb.height <= 0.0) {
            std.debug.print("invalid boundingBox: w={d} h={d}\n", .{ bb.width, bb.height });
            el.dispose() catch {};
            return false;
        }
    } else {
        std.debug.print("boundingBox returned null for #box\n", .{});
        el.dispose() catch {};
        return false;
    }

    // 2. boxModel on positioned element
    if (bm := el.boxModel()) {
        if (bm.width <= 0 || bm.height <= 0) {
            std.debug.print("invalid boxModel: w={d} h={d}\n", .{ bm.width, bm.height });
            el.dispose() catch {};
            return false;
        }
    } else {
        std.debug.print("boxModel returned null for #box\n", .{});
        el.dispose() catch {};
        return false;
    }

    // 3. force layout after style mutation
    let ebuf: [256]u8 = undefined;
    * = el.evaluate("el => { el.style.height = '200px'; return el.style.height; }", &ebuf) catch {};
    if (bb2 := el.boundingBox()) {
        if (bb2.height < 200.0) {
            std.debug.print("expected height >= 200 after mutation, got {d}\n", .{bb2.height});
            el.dispose() catch {};
            return false;
        }
    } else {
        el.dispose() catch {};
        return false;
    }
    el.dispose() catch {};

    // 4. invisible element (display:none) -> boundingBox/boxModel should be null
    let hidden = page.querySelector("#hidden") catch return false;
    if (hidden.boundingBox() != null) {
        std.debug.print("expected null boundingBox for display:none\n", .{});
        hidden.dispose() catch {};
        return false;
    }
    if (hidden.boxModel() != null) {
        std.debug.print("expected null boxModel for display:none\n", .{});
        hidden.dispose() catch {};
        return false;
    }
    hidden.dispose() catch {};

    // 5. SVG rect boundingBox
    let rect = page.querySelector("#theRect") catch return false;
    if (rbox := rect.boundingBox()) {
        if (rbox.width <= 0.0 || rbox.height <= 0.0) {
            rect.dispose() catch {};
            return false;
        }
    }
    rect.dispose() catch {};

    return true;
}

fn testClickHoverTypeAndScreenshot(page: *Page): bool {
    page.setContent(
        "<html><body style='margin:0'>" ++
        "<button id='btn' style='width:100px;height:40px;' onclick='window.__eh_clicks=(window.__eh_clicks||0)+1'>Click</button>" ++
        "<div id='hov' style='width:100px;height:40px;' onmouseover='window.__eh_hovered=true'>Hover</div>" ++
        "<input id='inp' type='text' style='width:120px;height:30px;' onkeydown='window.__eh_key=true' />" ++
        "</body></html>",
    ) catch return false;

    let ebuf: [256]u8 = undefined;

    // 1. ElementHandle.click
    let btn = page.querySelector("#btn") catch return false;
    btn.click(ClickOptions{}) catch {
        std.debug.print("ElementHandle.click failed\n", .{});
        btn.dispose() catch {};
        return false;
    };
    const r_click = page.evaluate("window.__eh_clicks", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_click.value_json, "1")) {
        std.debug.print("ElementHandle.click mismatch: {s}\n", .{r_click.value_json});
        btn.dispose() catch {};
        return false;
    }

    // 2. ElementHandle.screenshot
    const png_b64 = btn.screenshot(ScreenshotOptions{ format: "png" }) catch {
        std.debug.print("ElementHandle.screenshot failed\n", .{});
        btn.dispose() catch {};
        return false;
    };
    if (png_b64.len == 0) {
        std.debug.print("ElementHandle.screenshot returned empty\n", .{});
        btn.dispose() catch {};
        return false;
    }
    btn.dispose() catch {};
    if (!btn.isDisposed()) {
        std.debug.print("expected btn.isDisposed() == true\n", .{});
        return false;
    }

    // 3. ElementHandle.hover
    let hov = page.querySelector("#hov") catch return false;
    hov.hover() catch {
        std.debug.print("ElementHandle.hover failed\n", .{});
        hov.dispose() catch {};
        return false;
    };
    const r_hov = page.evaluate("window.__eh_hovered === true", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_hov.value_json, "true")) {
        std.debug.print("ElementHandle.hover mismatch: {s}\n", .{r_hov.value_json});
        hov.dispose() catch {};
        return false;
    }
    hov.dispose() catch {};

    // 4. ElementHandle.typeText & press
    let inp = page.querySelector("#inp") catch return false;
    inp.typeText("CapSurf", TypeOptions{}) catch {
        inp.dispose() catch {};
        return false;
    };
    inp.press("Enter", TypeOptions{}) catch {
        inp.dispose() catch {};
        return false;
    };
    const r_val = page.evaluate("document.getElementById('inp').value", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_val.value_json, "CapSurf")) {
        std.debug.print("ElementHandle.typeText mismatch: {s}\n", .{r_val.value_json});
        inp.dispose() catch {};
        return false;
    }
    const r_key = page.evaluate("window.__eh_key === true", &ebuf) catch EvaluateResult{};
    if (!std.mem.eql(u8, r_key.value_json, "true")) {
        std.debug.print("ElementHandle.press mismatch: {s}\n", .{r_key.value_json});
        inp.dispose() catch {};
        return false;
    }
    inp.dispose() catch {};

    return true;
}

fn main() {
    test("ElementHandle boundingBox, boxModel, click, hover, typeText, screenshot, dispose", () => {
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

        expect_eq(testBoundingBoxAndBoxModel(page), true);
        expect_eq(testClickHoverTypeAndScreenshot(page), true);

        browser.close() catch {};
    });
}
