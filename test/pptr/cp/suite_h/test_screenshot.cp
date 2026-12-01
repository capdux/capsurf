import {
    Puppeteer,
    Browser,
    Page,
    ElementHandle,
    Viewport,
    LaunchOptions,
    GoToOptions,
    ScreenshotOptions,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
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
        std.debug.print("[screenshot] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runScreenshotSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 10 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 10 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 10 };
    page.setViewport(Viewport{ width: 500, height: 500 }) catch {};

    let url_buf: [128]u8 = undefined;
    const grid_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/grid.html", .{http_port}) catch "http://127.0.0.1:19838/grid.html";
    page.goto(grid_url, GoToOptions{}) catch {};

    let sbuf = alloc.alloc(u8, 512 * 1024) catch return SuiteResult{ passed: 0, failed: 10 };
    defer alloc.free(sbuf);

    // 1. Page.screenshot should work (PNG)
    if (matchCase(case_filter, "should work")) {
        let ok = false;
        const shot = page.screenshot(ScreenshotOptions{ format: "png" }, sbuf) catch "";
        if (shot.len >= 32 && std.mem.startsWith(u8, shot, "iVBORw0KGgo")) {
            ok = true;
        }
        checkCase(ok, "1. Page.screenshot should work (PNG)", *passed, *failed);
    }

    // 2. Page.screenshot fullPage
    if (matchCase(case_filter, "fullPage")) {
        let ok = false;
        page.setContent("<body style='margin:0;height:1200px;background:#09f'><h1>Tall</h1></body>") catch {};
        const shot = page.screenshot(ScreenshotOptions{ format: "png", full_page: true }, sbuf) catch "";
        if (shot.len >= 32 && std.mem.startsWith(u8, shot, "iVBORw0KGgo")) {
            ok = true;
        }
        checkCase(ok, "2. Page.screenshot fullPage", *passed, *failed);
    }

    // 3. Page.screenshot jpeg format
    if (matchCase(case_filter, "jpeg")) {
        let ok = false;
        page.goto(grid_url, GoToOptions{}) catch {};
        const shot = page.screenshot(ScreenshotOptions{ format: "jpeg", quality: 80 }, sbuf) catch "";
        if (shot.len >= 16 && std.mem.startsWith(u8, shot, "/9j/")) {
            ok = true;
        }
        checkCase(ok, "3. Page.screenshot jpeg format", *passed, *failed);
    }

    // 4. Page.screenshot webp format
    if (matchCase(case_filter, "webp")) {
        let ok = false;
        const shot = page.screenshot(ScreenshotOptions{ format: "webp", quality: 80 }, sbuf) catch "";
        if (shot.len >= 16 && std.mem.startsWith(u8, shot, "UklGR")) {
            ok = true;
        }
        checkCase(ok, "4. Page.screenshot webp format", *passed, *failed);
    }

    // 5. Page.screenshot omitBackground
    if (matchCase(case_filter, "transparency")) {
        let ok = false;
        page.setContent("<body style='background:transparent'><span>hi</span></body>") catch {};
        const shot = page.screenshot(ScreenshotOptions{ format: "png", omit_background: true }, sbuf) catch "";
        if (shot.len >= 32 && std.mem.startsWith(u8, shot, "iVBORw0KGgo")) {
            ok = true;
        }
        checkCase(ok, "5. Page.screenshot allow transparency (omitBackground)", *passed, *failed);
    }

    // 6. Page.screenshot fromSurface false
    if (matchCase(case_filter, "fromSurface")) {
        let ok = false;
        const shot = page.screenshot(ScreenshotOptions{ format: "png", from_surface: false }, sbuf) catch "";
        if (shot.len >= 32 && std.mem.startsWith(u8, shot, "iVBORw0KGgo")) {
            ok = true;
        }
        checkCase(ok, "6. Page.screenshot fromSurface: false", *passed, *failed);
    }

    // 7. Page.screenshot multiple pages
    if (matchCase(case_filter, "multiple pages")) {
        let ok = false;
        const p2 = browser.newPage() catch null;
        if (*pg2 := p2) {
            pg2.setViewport(Viewport{ width: 320, height: 240 }) catch {};
            pg2.setContent("<body style='background:#f00'><h2>Page2</h2></body>") catch {};
            const shot1 = page.screenshot(ScreenshotOptions{ format: "png" }, sbuf) catch "";
            const ok1 = shot1.len >= 32 && std.mem.startsWith(u8, shot1, "iVBORw0KGgo");
            const shot2 = pg2.screenshot(ScreenshotOptions{ format: "png" }, sbuf) catch "";
            const ok2 = shot2.len >= 32 && std.mem.startsWith(u8, shot2, "iVBORw0KGgo");
            pg2.close() catch {};
            ok = ok1 && ok2;
        }
        checkCase(ok, "7. Page.screenshot in multiple pages", *passed, *failed);
    }

    // 8. ElementHandle.screenshot should work
    if (matchCase(case_filter, "ElementHandle.screenshot")) {
        let ok = false;
        page.goto(grid_url, GoToOptions{}) catch {};
        const el = page.querySelector("#box") catch null;
        if (*elem := el) {
            const shot = elem.screenshot(ScreenshotOptions{ format: "png" }) catch "";
            if (shot.len >= 32 && std.mem.startsWith(u8, shot, "iVBORw0KGgo")) {
                ok = true;
            }
        }
        checkCase(ok, "8. ElementHandle.screenshot should work", *passed, *failed);
    }

    // 9. Page.screenshot after viewport resize
    if (matchCase(case_filter, "viewport")) {
        let ok = false;
        page.setViewport(Viewport{ width: 800, height: 600 }) catch {};
        const s1 = page.screenshot(ScreenshotOptions{ format: "png" }, sbuf) catch "";
        const len1 = s1.len;
        page.setViewport(Viewport{ width: 200, height: 200 }) catch {};
        const s2 = page.screenshot(ScreenshotOptions{ format: "png" }, sbuf) catch "";
        const len2 = s2.len;
        if (len1 >= 32 && len2 >= 32) {
            ok = true;
        }
        checkCase(ok, "9. Page.screenshot after viewport resize", *passed, *failed);
    }

    // 10. Page.screenshot on closed page returns error
    if (matchCase(case_filter, "closed")) {
        let ok = false;
        const p3 = browser.newPage() catch null;
        if (*pg3 := p3) {
            pg3.close() catch {};
            let threw = false;
            * = pg3.screenshot(ScreenshotOptions{ format: "png" }, sbuf) catch {
                threw = true;
            };
            ok = threw;
        }
        checkCase(ok, "10. Page.screenshot on closed page rejects", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
