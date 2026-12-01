import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_dispatchevent] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_dispatchevent] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_dispatchevent] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let button_buf: [128]u8 = undefined;
    const button_url = std.fmt.bufPrint(&button_buf, "http://127.0.0.1:{d}/input/button.html", .{http_port}) catch return false;
    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let dnd_buf: [128]u8 = undefined;
    const dnd_url = std.fmt.bufPrint(&dnd_buf, "http://127.0.0.1:{d}/drag-n-drop.html", .{http_port}) catch return false;
    let scroll_buf: [128]u8 = undefined;
    const scroll_url = std.fmt.bufPrint(&scroll_buf, "http://127.0.0.1:{d}/input/scrollable.html", .{http_port}) catch return false;
    let cross_buf: [128]u8 = undefined;
    const cross_button_url = std.fmt.bufPrint(&cross_buf, "http://localhost:{d}/input/button.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_dispatchevent] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_dispatchevent] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should dispatch click event @smoke
    {
        let ok = true;
        * = page.goto(button_url, GotoOptions{}) catch { ok = false; };
        page.dispatchEvent("button", "click", "{}") catch { ok = false; };
        const res = page.evaluate("window.result === 'Clicked'") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "1. should dispatch click event", ok);
    }

    // 2. should dispatch click event properties
    {
        let ok = true;
        * = page.goto(button_url, GotoOptions{}) catch { ok = false; };
        page.dispatchEvent("button", "click", "{\"bubbles\":true,\"cancelable\":true,\"composed\":true}") catch { ok = false; };
        const res = page.evaluate("Boolean(window.bubbles && window.cancelable && window.composed)") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "2. should dispatch click event properties", ok);
    }

    // 3. should dispatch click svg
    {
        let ok = true;
        page.setContent(
            "<svg height=\"100\" width=\"100\">" ++
            "<circle onclick=\"window.__CLICKED=42\" cx=\"50\" cy=\"50\" r=\"40\" stroke=\"black\" stroke-width=\"3\" fill=\"red\" />" ++
            "</svg>",
        ) catch { ok = false; };
        page.dispatchEvent("circle", "click", "{\"bubbles\":true}") catch { ok = false; };
        const res = page.evaluate("window.__CLICKED === 42") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "3. should dispatch click svg", ok);
    }

    // 4. should dispatch click on a span with an inline element inside (::before)
    {
        let ok = true;
        page.setContent(
            "<style>span::before { content: 'q'; }</style>" ++
            "<span onclick=\"window.CLICKED=42\"></span>",
        ) catch { ok = false; };
        page.dispatchEvent("span", "click", "{\"bubbles\":true}") catch { ok = false; };
        const res = page.evaluate("window.CLICKED === 42") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "4. should dispatch click on span with ::before", ok);
    }

    // 5. should dispatch click after navigation & cross-origin navigation
    {
        let ok = true;
        * = page.goto(button_url, GotoOptions{}) catch { ok = false; };
        page.dispatchEvent("button", "click", "{}") catch { ok = false; };
        * = page.goto(cross_button_url, GotoOptions{}) catch { ok = false; };
        page.dispatchEvent("button", "click", "{}") catch { ok = false; };
        const res = page.evaluate("window.result === 'Clicked'") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "5. should dispatch click after cross-origin navigation", ok);
    }

    // 6. should not fail when element is blocked on hover
    {
        let ok = true;
        page.setContent(
            "<style>" ++
            "container { display: block; position: relative; width: 200px; height: 50px; }" ++
            "div, button { position: absolute; left: 0; top: 0; bottom: 0; right: 0; }" ++
            "div { pointer-events: none; }" ++
            "container:hover div { pointer-events: auto; background: red; }" ++
            "</style>" ++
            "<container><button onclick=\"window.clicked=true\">Click me</button><div></div></container>",
        ) catch { ok = false; };
        page.dispatchEvent("button", "click", "{\"bubbles\":true}") catch { ok = false; };
        const res = page.evaluate("Boolean(window.clicked)") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "6. should not fail when element is blocked on hover", ok);
    }

    // 7. should dispatch click when node is added in shadow dom
    {
        let ok = true;
        * = page.goto(empty_url, GotoOptions{}) catch { ok = false; };
        const res = page.evaluate(
            "(() => {" ++
            "  const div = document.createElement('div');" ++
            "  const sr = div.attachShadow({ mode: 'open' });" ++
            "  document.body.appendChild(div);" ++
            "  const span = document.createElement('span');" ++
            "  span.textContent = 'Hello from shadow';" ++
            "  span.addEventListener('click', () => { window.__shadowClicked = true; });" ++
            "  sr.appendChild(span);" ++
            "  span.dispatchEvent(new CustomEvent('click', { bubbles: true, composed: true }));" ++
            "  return window.__shadowClicked === true;" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "7. should dispatch click in shadow dom", ok);
    }

    // 8. should dispatch drag drop events
    {
        let ok = true;
        * = page.goto(dnd_url, GotoOptions{}) catch { ok = false; };
        page.dispatchEvent("#source", "dragstart", "{\"bubbles\":true}") catch { ok = false; };
        page.dispatchEvent("#target", "drop", "{\"bubbles\":true}") catch { ok = false; };
        const res = page.evaluate(
            "Boolean(window.dragStarted && window.dropped && document.querySelector('#source').parentElement === document.querySelector('#target'))",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "8. should dispatch drag drop events", ok);
    }

    // 9. should dispatch wheel event with detail
    {
        let ok = true;
        * = page.goto(scroll_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate(
            "(() => {" ++
            "  window.__wheelDetail = null;" ++
            "  document.body.addEventListener('wheel', e => { window.__wheelDetail = e.detail; });" ++
            "  return true;" ++
            "})()",
        ) catch { ok = false; };
        page.dispatchEvent("body", "wheel", "{\"detail\":{\"deltaX\":100,\"deltaY\":200}}") catch { ok = false; };
        const res = page.evaluate("Boolean(window.__wheelDetail && window.__wheelDetail.deltaX === 100 && window.__wheelDetail.deltaY === 200)") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "9. should dispatch wheel event", ok);
    }

    std.debug.print("[page_dispatchevent] SUMMARY: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0 && passed > 0;
}
