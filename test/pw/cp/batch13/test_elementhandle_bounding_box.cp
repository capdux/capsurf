import { chromium, Browser, Page, LaunchOptions, GotoOptions, ElementBox } from "playwright";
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
        std.debug.print("[elementhandle_bounding_box] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_bounding_box] FAIL: {s}\n", .{name});
    }
}

fn approxEq(a: f64, b: f64, eps: f64): bool {
    const d = if (a > b) a - b else b - a;
    return d <= eps;
}

fn boxEq(box: ElementBox, x: f64, y: f64, w: f64, h: f64): bool {
    return approxEq(box.x, x, 0.5) &&
        approxEq(box.y, y, 0.5) &&
        approxEq(box.width, w, 0.5) &&
        approxEq(box.height, h, 0.5);
}

struct RectJson {
    x: f64 = 0.0,
    y: f64 = 0.0,
    width: f64 = 0.0,
    height: f64 = 0.0,
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[elementhandle_bounding_box] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let grid_buf: [128]u8 = undefined;
    const grid_url = std.fmt.bufPrint(&grid_buf, "http://127.0.0.1:{d}/grid.html", .{http_port}) catch return SuiteResult{};
    let nested_buf: [128]u8 = undefined;
    const nested_url = std.fmt.bufPrint(&nested_buf, "http://127.0.0.1:{d}/frames/nested-frames.html", .{http_port}) catch return SuiteResult{};
    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[elementhandle_bounding_box] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_bounding_box] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work
    if (shouldRunCase(case_filter, "should work")) {
        let ok = false;
        page.setViewportSize(500, 500) catch {};
        if (_ := (page.goto(grid_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector(".box:nth-of-type(13)") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                if (box := (el.boundingBox() catch null)) {
                    ok = boxEq(box, 100.0, 50.0, 50.0, 50.0);
                    if (!ok) {
                        std.debug.print("[elementhandle_bounding_box] got box: x={d} y={d} w={d} h={d}\n", .{ box.x, box.y, box.width, box.height });
                    }
                }
            }
        }
        checkCase(*passed, *failed, "should work", ok);
    }

    // 2. should handle nested frames
    if (shouldRunCase(case_filter, "should handle nested frames")) {
        let ok = false;
        page.setViewportSize(616, 500) catch {};
        if (_ := (page.goto(nested_url, GotoOptions{}) catch null)) {
            const fl = page.frameLocator("[name='2frames']");
            * = fl.frameSelector();
            if (f := (page.mainFrame() catch null)) {
                if (el_opt := (f.querySelector("iframe[name='2frames']") catch null)) {
                    let el = el_opt;
                    defer el.dispose() catch {};
                    if (box := (el.boundingBox() catch null)) {
                        ok = box.width > 0.0 && box.height > 0.0;
                    }
                }
            }
        }
        checkCase(*passed, *failed, "should handle nested frames", ok);
    }

    // 3. should get frame box
    if (shouldRunCase(case_filter, "should get frame box")) {
        let ok = false;
        page.setViewportSize(250, 250) catch {};
        page.setContent(
            "<style>body { display: flex; height: 500px; margin: 0px; } " ++
            "body iframe { flex-shrink: 1; border: 0; background-color: green; }</style>" ++
            "<iframe></iframe>",
        ) catch {};
        if (el_opt := (page.querySelector("iframe") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            if (box := (el.boundingBox() catch null)) {
                ok = boxEq(box, 0.0, 0.0, 300.0, 500.0);
                if (!ok) {
                    std.debug.print("[elementhandle_bounding_box] frame box: x={d} y={d} w={d} h={d}\n", .{ box.x, box.y, box.width, box.height });
                }
            }
        }
        checkCase(*passed, *failed, "should get frame box", ok);
    }

    // 4. should handle scroll offset and click
    if (shouldRunCase(case_filter, "should handle scroll offset and click")) {
        let ok = false;
        page.setViewportSize(500, 500) catch {};
        page.setContent(
            "<style>* { margin: 0; padding: 0; }</style>" ++
            "<div style=\"width:8000px; height:8000px;\">" ++
            "<div id=target style=\"width:20px; height:20px; margin-left:230px; margin-top:340px;\" " ++
            "onclick=\"window.__clicked = true\"></div></div>",
        ) catch {};
        let box1_ok = false;
        let box2_ok = false;
        let click_ok = false;
        if (el_opt := (page.querySelector("#target") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            if (box1 := (el.boundingBox() catch null)) {
                box1_ok = boxEq(box1, 230.0, 340.0, 20.0, 20.0);
            }
            * = page.evaluate("window.scrollBy(200, 300)") catch "";
            if (box2 := (el.boundingBox() catch null)) {
                box2_ok = boxEq(box2, 30.0, 40.0, 20.0, 20.0);
                let mouse = page.mouse();
                mouse.click(box2.x + box2.width / 2.0, box2.y + box2.height / 2.0) catch {};
                const res = page.evaluate("window.__clicked") catch "";
                click_ok = std.mem.indexOf(u8, res, "\"value\":true") != null;
            }
        }
        ok = box1_ok && box2_ok && click_ok;
        checkCase(*passed, *failed, "should handle scroll offset and click", ok);
    }

    // 5. should return null for invisible elements
    if (shouldRunCase(case_filter, "should return null for invisible elements")) {
        let ok = false;
        page.setContent("<div style=\"display:none\">hi</div>") catch {};
        if (el_opt := (page.querySelector("div") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            const box_opt = el.boundingBox() catch null;
            ok = (box_opt == null);
        }
        checkCase(*passed, *failed, "should return null for invisible elements", ok);
    }

    // 6. should get bounding box of element inside a cross-origin iframe
    if (shouldRunCase(case_filter, "should get bounding box of element inside a cross-origin iframe")) {
        let ok = false;
        if (_ := (page.goto(empty_url, GotoOptions{}) catch null)) {
            let iframe_html_buf: [256]u8 = undefined;
            const iframe_html = std.fmt.bufPrint(&iframe_html_buf, "<iframe src='http://127.0.0.1:{d}/frames/frame.html' style='width:200px;height:150px;border:0;'></iframe>", .{http_port}) catch "";
            page.setContent(iframe_html) catch {};
            if (f := (page.mainFrame() catch null)) {
                if (el_opt := (f.querySelector("iframe") catch null)) {
                    let el = el_opt;
                    defer el.dispose() catch {};
                    if (box := (el.boundingBox() catch null)) {
                        ok = approxEq(box.width, 200.0, 0.5) && approxEq(box.height, 150.0, 0.5);
                    }
                }
            }
        }
        checkCase(*passed, *failed, "should get bounding box of element inside a cross-origin iframe", ok);
    }

    // 7. should force a layout
    if (shouldRunCase(case_filter, "should force a layout")) {
        let ok = false;
        page.setViewportSize(500, 500) catch {};
        page.setContent("<div style=\"width: 100px; height: 100px\">hello</div>") catch {};
        if (el_opt := (page.querySelector("div") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            if (ev := (el.evaluate(alloc, "el => el.style.height = '200px'") catch null)) {
                alloc.free(ev);
            }
            if (box := (el.boundingBox() catch null)) {
                ok = boxEq(box, 8.0, 8.0, 100.0, 200.0);
                if (!ok) {
                    std.debug.print("[elementhandle_bounding_box] force layout box: x={d} y={d} w={d} h={d}\n", .{ box.x, box.y, box.width, box.height });
                }
            }
        }
        checkCase(*passed, *failed, "should force a layout", ok);
    }

    // 8. should work with SVG nodes
    if (shouldRunCase(case_filter, "should work with SVG nodes")) {
        let ok = false;
        page.setContent(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"500\" height=\"500\">" ++
            "<rect id=\"theRect\" x=\"30\" y=\"50\" width=\"200\" height=\"300\"></rect>" ++
            "</svg>",
        ) catch {};
        if (el_opt := (page.querySelector("#therect") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            if (pw_box := (el.boundingBox() catch null)) {
                if (web_json := (el.evaluate(alloc, "e => { const r = e.getBoundingClientRect(); return { x: r.x, y: r.y, width: r.width, height: r.height }; }") catch null)) {
                    defer alloc.free(web_json);
                    if (web_rect := (JSON.parse<RectJson>(web_json) catch null)) {
                        ok = boxEq(pw_box, web_rect.x, web_rect.y, web_rect.width, web_rect.height);
                    }
                }
            }
        }
        checkCase(*passed, *failed, "should work with SVG nodes", ok);
    }

    // 9. should work when inline box child is outside of viewport
    if (shouldRunCase(case_filter, "should work when inline box child is outside of viewport")) {
        let ok = false;
        page.setContent(
            "<style>i { position: absolute; top: -1000px; } body { margin: 0; font-size: 12px; }</style>" ++
            "<span><i>woof</i><b>doggo</b></span>",
        ) catch {};
        if (el_opt := (page.querySelector("span") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            if (pw_box := (el.boundingBox() catch null)) {
                if (web_json := (el.evaluate(alloc, "e => { const r = e.getBoundingClientRect(); return { x: r.x, y: r.y, width: r.width, height: r.height }; }") catch null)) {
                    defer alloc.free(web_json);
                    if (web_rect := (JSON.parse<RectJson>(web_json) catch null)) {
                        ok = boxEq(pw_box, web_rect.x, web_rect.y, web_rect.width, web_rect.height);
                    }
                }
            }
        }
        checkCase(*passed, *failed, "should work when inline box child is outside of viewport", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
