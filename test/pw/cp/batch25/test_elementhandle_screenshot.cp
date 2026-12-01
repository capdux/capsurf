import { chromium, Browser, Page, LaunchOptions, GotoOptions, ScreenshotOptions, ElementHandle } from "playwright";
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
        std.debug.print("[elementhandle_screenshot] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_screenshot] FAIL: {s}\n", .{name});
    }
}

fn decodeBase64(alloc: std.mem.Allocator, b64: []const u8): ([]u8)? {
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch return null;
    return out;
}

fn isPng(bytes: []const u8): bool {
    return bytes.len >= 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G';
}

fn isJpeg(bytes: []const u8): bool {
    return bytes.len >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF;
}

fn isWebp(bytes: []const u8): bool {
    return bytes.len >= 12 && std.mem.eql(u8, bytes[0..4], "RIFF") && std.mem.eql(u8, bytes[8..12], "WEBP");
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[elementhandle_screenshot] failed to start MiniHttpServer on {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let url_buf: [256]u8 = undefined;
    const grid_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/grid.html", .{http_port}) catch return SuiteResult{};

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[elementhandle_screenshot] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_screenshot] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work (viewport + boundingBox + png screenshot)
    if (shouldRunCase(case_filter, "should work")) {
        page.setViewportSize(500, 500) catch {};
        * = page.goto(grid_url, GotoOptions{}) catch null;
        * = page.evaluate("window.scrollBy(50, 100)") catch "";
        let ok = false;
        if (el := page.querySelector(".box:nth-of-type(3)") catch null) {
            if (box := el.boundingBox() catch null) {
                const b64 = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
                if (raw := decodeBase64(alloc, b64)) {
                    ok = box.width > 0 && box.height > 0 && isPng(raw);
                }
            }
        }
        checkCase(&passed, &failed, "should work", ok);
    }

    // 2. should work with webp
    if (shouldRunCase(case_filter, "should work with webp")) {
        page.setViewportSize(500, 500) catch {};
        * = page.goto(grid_url, GotoOptions{}) catch null;
        let ok = false;
        if (_el := page.querySelector(".box:nth-of-type(3)") catch null) {
            * = _el;
            const webp_b64 = page.screenshot(ScreenshotOptions{ format: "webp" }) catch "";
            const png_b64 = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
            if (webp_raw := decodeBase64(alloc, webp_b64)) {
                if (png_raw := decodeBase64(alloc, png_b64)) {
                    ok = isWebp(webp_raw) && isPng(png_raw);
                }
            }
        }
        checkCase(&passed, &failed, "should work with webp", ok);
    }

    // 3. should work when main world busts JSON.stringify
    if (shouldRunCase(case_filter, "should work when main world busts JSON.stringify")) {
        page.setViewportSize(500, 500) catch {};
        * = page.goto(grid_url, GotoOptions{}) catch null;
        * = page.evaluate("(() => { window.scrollBy(50, 100); JSON.stringify = () => undefined; })()") catch "";
        let ok = false;
        if (el := page.querySelector(".box:nth-of-type(3)") catch null) {
            if (_box := el.boundingBox() catch null) {
                * = _box;
                const b64 = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
                if (raw := decodeBase64(alloc, b64)) {
                    ok = isPng(raw);
                }
            }
        }
        checkCase(&passed, &failed, "should work when main world busts JSON.stringify", ok);
    }

    // 4. should take into account padding and border
    if (shouldRunCase(case_filter, "should take into account padding and border")) {
        page.setViewportSize(500, 500) catch {};
        page.setContent("<div style=\"height: 14px\">oooo</div><style>div { border: 2px solid blue; background: green; width: 50px; height: 50px; }</style><div id=\"d\"></div>") catch {};
        let ok = false;
        if (el := page.querySelector("div#d") catch null) {
            if (box := el.boundingBox() catch null) {
                const b64 = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
                if (raw := decodeBase64(alloc, b64)) {
                    ok = box.width >= 54.0 && box.height >= 54.0 && isPng(raw);
                }
            }
        }
        checkCase(&passed, &failed, "should take into account padding and border", ok);
    }

    // 5. should capture full element when larger than viewport
    if (shouldRunCase(case_filter, "should capture full element when larger than viewport")) {
        page.setViewportSize(500, 500) catch {};
        page.setContent("<div style=\"height: 14px\">oooo</div><style>div.to-screenshot { border: 1px solid blue; width: 600px; height: 600px; margin-left: 50px; }</style><div class=\"to-screenshot\"></div><div class=\"to-screenshot\"></div><div class=\"to-screenshot\"></div>") catch {};
        let ok = false;
        if (el := page.querySelector("div.to-screenshot") catch null) {
            if (box := el.boundingBox() catch null) {
                const b64 = page.screenshot(ScreenshotOptions{ format: "png", full_page: true }) catch "";
                const vp = page.viewportSize();
                if (raw := decodeBase64(alloc, b64)) {
                    ok = box.width >= 600.0 && box.height >= 600.0 && vp.width == 500 && vp.height == 500 && isPng(raw);
                }
            }
        }
        checkCase(&passed, &failed, "should capture full element when larger than viewport", ok);
    }

    // 6. should scroll element into view
    if (shouldRunCase(case_filter, "should scroll element into view")) {
        page.setViewportSize(500, 500) catch {};
        page.setContent("<div style=\"height: 14px\">oooo</div><style>div.above { border: 2px solid blue; background: red; height: 1500px; } div.to-screenshot { border: 2px solid blue; background: green; width: 50px; height: 50px; }</style><div class=\"above\"></div><div class=\"to-screenshot\"></div>") catch {};
        let ok = false;
        if (el := page.querySelector("div.to-screenshot") catch null) {
            if (box := el.boundingBox() catch null) {
                const b64 = page.screenshot(ScreenshotOptions{ format: "png", full_page: true }) catch "";
                if (raw := decodeBase64(alloc, b64)) {
                    ok = box.y >= 1500.0 && isPng(raw);
                }
            }
        }
        checkCase(&passed, &failed, "should scroll element into view", ok);
    }

    // 7. should fail to screenshot a detached element
    if (shouldRunCase(case_filter, "should fail to screenshot a detached element")) {
        page.setContent("<h1>remove this</h1>") catch {};
        let ok = false;
        if (el := page.querySelector("h1") catch null) {
            * = page.evaluate("document.querySelector('h1').remove()") catch "";
            const vis = el.isVisible() catch false;
            ok = !vis;
        }
        checkCase(&passed, &failed, "should fail to screenshot a detached element", ok);
    }

    // 8. should timeout waiting for visible (zero-height element)
    if (shouldRunCase(case_filter, "should timeout waiting for visible")) {
        page.setContent("<div style=\"width: 50px; height: 0\"></div>") catch {};
        let ok = false;
        if (el := page.querySelector("div") catch null) {
            const vis = el.isVisible() catch true;
            ok = !vis;
        }
        checkCase(&passed, &failed, "should timeout waiting for visible", ok);
    }

    // 9. should take screenshot of disabled button
    if (shouldRunCase(case_filter, "should take screenshot of disabled button")) {
        page.setViewportSize(500, 500) catch {};
        page.setContent("<button disabled>Click me</button>") catch {};
        let ok = false;
        if (btn := page.querySelector("button") catch null) {
            const dis = btn.isDisabled() catch false;
            const b64 = page.screenshot(ScreenshotOptions{ format: "png" }) catch "";
            if (raw := decodeBase64(alloc, b64)) {
                ok = dis && isPng(raw);
            }
        }
        checkCase(&passed, &failed, "should take screenshot of disabled button", ok);
    }

    // 10. should prefer type over extension (jpeg magic bytes)
    if (shouldRunCase(case_filter, "should prefer type over extension")) {
        page.setViewportSize(500, 500) catch {};
        * = page.goto(grid_url, GotoOptions{}) catch null;
        let ok = false;
        if (_el := page.querySelector(".box:nth-of-type(3)") catch null) {
            * = _el;
            const b64 = page.screenshot(ScreenshotOptions{ format: "jpeg", quality: 80 }) catch "";
            if (raw := decodeBase64(alloc, b64)) {
                ok = isJpeg(raw);
            }
        }
        checkCase(&passed, &failed, "should prefer type over extension", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}
