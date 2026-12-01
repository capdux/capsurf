import {
    Puppeteer,
    Browser,
    Page,
    Viewport,
    MediaFeature,
    GeolocationOptions,
    NetworkConditions,
    KnownDevices,
    LaunchOptions,
    GoToOptions,
    EvaluateResult,
    ClickOptions,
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
        std.debug.print("[emulation] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runEmulationSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 14 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 14 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 14 };

    // 1. Page.viewport: should get the proper viewport size
    if (matchCase(case_filter, "proper viewport size")) {
        let ok = false;
        const vp0 = page.viewport();
        if (vp0.width == 1280 && vp0.height == 720) {
            if ((page.setViewport(Viewport{ width: 123, height: 456 }) catch null) != null) {
                const vp1 = page.viewport();
                if (vp1.width == 123 && vp1.height == 456) ok = true;
            }
        }
        * = page.setViewport(Viewport{ width: 800, height: 600 }) catch {};
        checkCase(ok, "1. Page.viewport get and setViewport", *passed, *failed);
    }

    // 2. Page.viewport: should support mobile emulation
    if (matchCase(case_filter, "mobile emulation")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/mobile.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            const iphone = KnownDevices.iPhone12();
            if ((page.setViewport(iphone.viewport) catch null) != null) {
                let ebuf: [64]u8 = undefined;
                const ev = page.evaluate("window.innerWidth", &ebuf) catch EvaluateResult{};
                if (!ev.has_exception && std.mem.eql(u8, ev.value_json, "390")) {
                    * = page.setViewport(Viewport{ width: 400, height: 300 }) catch {};
                    const ev2 = page.evaluate("window.innerWidth", &ebuf) catch EvaluateResult{};
                    if (!ev2.has_exception && std.mem.eql(u8, ev2.value_json, "400")) ok = true;
                }
            }
        }
        checkCase(ok, "2. Page.viewport mobile emulation", *passed, *failed);
    }

    // 3. Page.viewport: should support touch emulation
    if (matchCase(case_filter, "touch emulation")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/mobile.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            let ebuf0: [64]u8 = undefined;
            let ebuf1: [64]u8 = undefined;
            let ebuf2: [64]u8 = undefined;
            const ev0 = page.evaluate("'ontouchstart' in window", &ebuf0) catch EvaluateResult{};
            const iphone = KnownDevices.iPhone12();
            * = page.setViewport(iphone.viewport) catch {};
            const ev1 = page.evaluate("'ontouchstart' in window", &ebuf1) catch EvaluateResult{};
            * = page.setViewport(Viewport{ width: 100, height: 100, has_touch: false }) catch {};
            const ev2 = page.evaluate("'ontouchstart' in window", &ebuf2) catch EvaluateResult{};
            if (std.mem.eql(u8, ev0.value_json, "false") &&
                std.mem.eql(u8, ev1.value_json, "true") &&
                std.mem.eql(u8, ev2.value_json, "false"))
            {
                ok = true;
            } else {
                std.debug.print("[emulation] touch-emulation got ev0='{s}' ev1='{s}' ev2='{s}'\n", .{ ev0.value_json, ev1.value_json, ev2.value_json });
            }
        }
        checkCase(ok, "3. Page.viewport touch emulation", *passed, *failed);
    }

    // 4. Page.viewport: detect touch on navigation
    if (matchCase(case_filter, "detect touch")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/detect-touch.html", .{http_port}) catch "";
        if (url.len > 0) {
            * = page.setViewport(Viewport{ width: 800, height: 600, has_touch: false }) catch {};
            * = page.goto(url, GoToOptions{}) catch {};
            let ebuf0: [64]u8 = undefined;
            let ebuf1: [64]u8 = undefined;
            const ev0 = page.evaluate("document.body.textContent.trim()", &ebuf0) catch EvaluateResult{};
            const iphone = KnownDevices.iPhone12();
            * = page.setViewport(iphone.viewport) catch {};
            * = page.goto(url, GoToOptions{}) catch {};
            const ev1 = page.evaluate("document.body.textContent.trim()", &ebuf1) catch EvaluateResult{};
            if (std.mem.indexOf(u8, ev0.value_json, "NO") != null && std.mem.indexOf(u8, ev1.value_json, "YES") != null) {
                ok = true;
            } else {
                std.debug.print("[emulation] detect-touch got ev0='{s}' ev1='{s}'\n", .{ ev0.value_json, ev1.value_json });
            }
        }
        checkCase(ok, "4. Page.viewport detect touch on navigation", *passed, *failed);
    }

    // 5. Page.viewport: update media queries when resolution changes
    if (matchCase(case_filter, "resolution changes")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/resolution.html", .{http_port}) catch "";
        if (url.len > 0) {
            let ebuf1: [64]u8 = undefined;
            let ebuf2: [64]u8 = undefined;
            * = page.setViewport(Viewport{ width: 800, height: 600, device_scale_factor: 1.0 }) catch {};
            * = page.goto(url, GoToOptions{}) catch {};
            const ev1 = page.evaluate("parseInt(getComputedStyle(document.querySelector('p')).fontSize, 10)", &ebuf1) catch EvaluateResult{};
            * = page.setViewport(Viewport{ width: 800, height: 600, device_scale_factor: 2.0 }) catch {};
            * = page.goto(url, GoToOptions{}) catch {};
            const ev2 = page.evaluate("parseInt(getComputedStyle(document.querySelector('p')).fontSize, 10)", &ebuf2) catch EvaluateResult{};
            if (std.mem.eql(u8, ev1.value_json, "1") && std.mem.eql(u8, ev2.value_json, "2")) {
                ok = true;
            }
        }
        checkCase(ok, "5. Page.viewport update media queries on DPR change", *passed, *failed);
    }

    // 6. Page.emulate: should work
    if (matchCase(case_filter, "Page.emulate should work")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/mobile.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            const iphone = KnownDevices.iPhone12();
            if ((page.emulate(iphone) catch null) != null) {
                let ebuf: [256]u8 = undefined;
                const ev_w = page.evaluate("window.innerWidth", &ebuf) catch EvaluateResult{};
                let ebuf2: [512]u8 = undefined;
                const ev_ua = page.evaluate("navigator.userAgent", &ebuf2) catch EvaluateResult{};
                if (std.mem.eql(u8, ev_w.value_json, "390") && std.mem.indexOf(u8, ev_ua.value_json, "iPhone") != null) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "6. Page.emulate should work", *passed, *failed);
    }

    // 7. Page.emulate: should work twice on about:blank
    if (matchCase(case_filter, "twice on about:blank")) {
        let ok = false;
        let nav_ok = true;
        * = page.goto("about:blank", GoToOptions{}) catch {
            nav_ok = false;
        };
        if (nav_ok) {
            const d1 = KnownDevices.iPhone13();
            const d2 = KnownDevices.iPadPro();
            if ((page.emulate(d1) catch null) != null && (page.emulate(d2) catch null) != null) {
                ok = true;
            }
        }
        checkCase(ok, "7. Page.emulate twice on about:blank", *passed, *failed);
    }

    // 8. Page.emulate: should support clicking
    if (matchCase(case_filter, "support clicking")) {
        let ok = false;
        const iphone = KnownDevices.iPhone12();
        if ((page.emulate(iphone) catch null) != null &&
            (page.setContent("<button id='btn' onclick='window.__emu_clicked = true'>Click</button>") catch null) != null)
        {
            if ((page.click("#btn", ClickOptions{}) catch null) != null) {
                let ebuf: [64]u8 = undefined;
                const ev = page.evaluate("Boolean(window.__emu_clicked)", &ebuf) catch EvaluateResult{};
                if (std.mem.eql(u8, ev.value_json, "true")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "8. Page.emulate support clicking", *passed, *failed);
    }

    // 9. Page.emulateMediaType: should work
    if (matchCase(case_filter, "emulateMediaType")) {
        let ok = false;
        let ebuf0: [64]u8 = undefined;
        let ebuf1: [64]u8 = undefined;
        let ebuf2: [64]u8 = undefined;
        let ebuf3: [64]u8 = undefined;
        const s0 = page.evaluate("matchMedia('screen').matches", &ebuf0) catch EvaluateResult{};
        * = page.emulateMediaType("print") catch {};
        const p1 = page.evaluate("matchMedia('print').matches", &ebuf1) catch EvaluateResult{};
        const s1 = page.evaluate("matchMedia('screen').matches", &ebuf2) catch EvaluateResult{};
        * = page.emulateMediaType("") catch {};
        const s2 = page.evaluate("matchMedia('screen').matches", &ebuf3) catch EvaluateResult{};
        if (std.mem.eql(u8, s0.value_json, "true") &&
            std.mem.eql(u8, p1.value_json, "true") &&
            std.mem.eql(u8, s1.value_json, "false") &&
            std.mem.eql(u8, s2.value_json, "true"))
        {
            ok = true;
        }
        checkCase(ok, "9. Page.emulateMediaType", *passed, *failed);
    }

    // 10. Page.emulateMediaFeatures: should work
    if (matchCase(case_filter, "emulateMediaFeatures")) {
        let ok = false;
        const feats: [2]MediaFeature = [
            MediaFeature{ name: "prefers-color-scheme", value: "dark" },
            MediaFeature{ name: "prefers-reduced-motion", value: "reduce" },
        ];
        if ((page.emulateMediaFeatures(&feats) catch null) != null) {
            let ebuf: [64]u8 = undefined;
            const dark = page.evaluate("matchMedia('(prefers-color-scheme: dark)').matches", &ebuf) catch EvaluateResult{};
            const red = page.evaluate("matchMedia('(prefers-reduced-motion: reduce)').matches", &ebuf) catch EvaluateResult{};
            if (std.mem.eql(u8, dark.value_json, "true") && std.mem.eql(u8, red.value_json, "true")) {
                ok = true;
            }
        }
        checkCase(ok, "10. Page.emulateMediaFeatures", *passed, *failed);
    }

    // 11. Page.emulateTimezone: should work
    if (matchCase(case_filter, "emulateTimezone")) {
        let ok = false;
        if ((page.emulateTimezone("America/Jamaica") catch null) != null) {
            let ebuf: [128]u8 = undefined;
            const ev = page.evaluate("new Date(1479579154987).toString()", &ebuf) catch EvaluateResult{};
            if (!ev.has_exception && (std.mem.indexOf(u8, ev.value_json, "Jamaica") != null || std.mem.indexOf(u8, ev.value_json, "EST") != null || std.mem.indexOf(u8, ev.value_json, "13:12:34") != null)) {
                ok = true;
            }
        }
        checkCase(ok, "11. Page.emulateTimezone", *passed, *failed);
    }

    // 12. Page.emulateVisionDeficiency & emulateCPUThrottling
    if (matchCase(case_filter, "VisionDeficiency")) {
        let ok = false;
        if ((page.emulateVisionDeficiency("achromatopsia") catch null) != null &&
            (page.emulateVisionDeficiency("none") catch null) != null &&
            (page.emulateCPUThrottling(2.0) catch null) != null &&
            (page.emulateCPUThrottling(1.0) catch null) != null)
        {
            ok = true;
        }
        checkCase(ok, "12. Page.emulateVisionDeficiency & emulateCPUThrottling", *passed, *failed);
    }

    // 13. Page.emulateNetworkConditions / setOfflineMode
    if (matchCase(case_filter, "NetworkConditions")) {
        let ok = false;
        if ((page.setOfflineMode(true) catch null) != null) {
            let ebuf1: [64]u8 = undefined;
            let ebuf2: [64]u8 = undefined;
            const off1 = page.evaluate("navigator.onLine", &ebuf1) catch EvaluateResult{};
            * = page.emulateNetworkConditions(NetworkConditions{ offline: false }) catch {};
            const off2 = page.evaluate("navigator.onLine", &ebuf2) catch EvaluateResult{};
            if (std.mem.eql(u8, off1.value_json, "false") && std.mem.eql(u8, off2.value_json, "true")) {
                ok = true;
            }
        }
        checkCase(ok, "13. Page.emulateNetworkConditions & setOfflineMode", *passed, *failed);
    }

    // 14. Page.setGeolocation
    if (matchCase(case_filter, "setGeolocation")) {
        let ok = false;
        if ((page.setGeolocation(GeolocationOptions{ latitude: 59.95, longitude: 30.31, accuracy: 10.0 }) catch null) != null) {
            ok = true;
        }
        checkCase(ok, "14. Page.setGeolocation", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
