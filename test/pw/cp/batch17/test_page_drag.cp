import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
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
        std.debug.print("[page_drag] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_drag] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(19765);
    if (!srv.start()) {
        std.debug.print("[page_drag] failed to start MiniHttpServer on 19765\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_drag] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_drag] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke (hover + mouse.down + hover + mouse.up)
    if (shouldRunCase(case_filter, "should work @smoke")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19765/drag-n-drop.html", GotoOptions{}) catch { ok = false; };
        page.hover("#source") catch { ok = false; };
        let mouse = page.mouse();
        mouse.down() catch { ok = false; };
        page.hover("#target") catch { ok = false; };
        mouse.up() catch { ok = false; };
        const res = page.evaluate("document.querySelector('#target').contains(document.querySelector('#source'))") catch "false";
        checkCase(&passed, &failed, "should work @smoke", ok && std.mem.indexOf(u8, res, "true") != null);
    }

    // 2. should work with the helper method (page.dragAndDrop)
    if (shouldRunCase(case_filter, "should work with the helper method")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19765/drag-n-drop.html", GotoOptions{}) catch { ok = false; };
        page.dragAndDrop("#source", "#target") catch { ok = false; };
        const res = page.evaluate("document.querySelector('#target').contains(document.querySelector('#source'))") catch "false";
        checkCase(&passed, &failed, "should work with the helper method", ok && std.mem.indexOf(u8, res, "true") != null);
    }

    // 3. should cancel on escape
    if (shouldRunCase(case_filter, "should cancel on escape")) {
        let ok = true;
        * = page.goto("http://127.0.0.1:19765/drag-n-drop.html", GotoOptions{}) catch { ok = false; };
        page.hover("#source") catch { ok = false; };
        let mouse = page.mouse();
        mouse.down() catch { ok = false; };
        let kb = page.keyboard();
        kb.press("Escape") catch { ok = false; };
        mouse.up() catch { ok = false; };
        const res = page.evaluate("document.querySelector('#target').contains(document.querySelector('#source'))") catch "true";
        checkCase(&passed, &failed, "should cancel on escape", ok && std.mem.indexOf(u8, res, "false") != null);
    }

    // 4. should work if not doing a drag (mouse move/down/move/up)
    if (shouldRunCase(case_filter, "should work if not doing a drag")) {
        page.setContent(
            "<body style=\"margin:0;padding:0;width:300px;height:300px;\"><script>" ++
            "window.__events=[];" ++
            "for(const ev of ['mousemove','mousedown','mouseup']){" ++
            "  document.documentElement.addEventListener(ev,e=>window.__events.push(ev+' at '+e.clientX+';'+e.clientY));" ++
            "}" ++
            "</script></body>",
        ) catch {};
        let mouse = page.mouse();
        mouse.move(50, 50) catch {};
        mouse.down() catch {};
        mouse.move(100, 100) catch {};
        mouse.up() catch {};
        const res = page.evaluate("JSON.stringify(window.__events)") catch "[]";
        const has_all = std.mem.indexOf(u8, res, "mousemove at 50;50") != null &&
            std.mem.indexOf(u8, res, "mousedown at 50;50") != null &&
            std.mem.indexOf(u8, res, "mousemove at 100;100") != null &&
            std.mem.indexOf(u8, res, "mouseup at 100;100") != null;
        checkCase(&passed, &failed, "should work if not doing a drag", has_all);
    }

    // 5. should report event.buttons
    if (shouldRunCase(case_filter, "should report event.buttons")) {
        page.setContent(
            "<body style=\"margin:0;padding:0;\"><div id=\"box\" style=\"width:200px;height:200px;background:blue;\"></div>" ++
            "<script>" ++
            "window.__logs=[];const d=document.getElementById('box');" ++
            "function onE(e){window.__logs.push(e.type+':'+e.buttons);}" ++
            "d.addEventListener('mousedown',onE);d.addEventListener('mousemove',onE);d.addEventListener('mouseup',onE);" ++
            "</script></body>",
        ) catch {};
        let mouse = page.mouse();
        mouse.move(20, 20) catch {};
        mouse.down() catch {};
        mouse.move(40, 40) catch {};
        mouse.up() catch {};
        const res = page.evaluate("JSON.stringify(window.__logs)") catch "[]";
        const has_btns = std.mem.indexOf(u8, res, "mousemove:0") != null &&
            std.mem.indexOf(u8, res, "mousedown:1") != null &&
            std.mem.indexOf(u8, res, "mousemove:1") != null &&
            std.mem.indexOf(u8, res, "mouseup:0") != null;
        checkCase(&passed, &failed, "should report event.buttons", has_btns);
    }

    // 6. should handle custom dataTransfer
    if (shouldRunCase(case_filter, "should handle custom dataTransfer")) {
        page.setContent(
            "<button id=\"btn\" draggable=\"true\">Draggable</button>" ++
            "<div id=\"drop\" style=\"width:100px;height:100px;\">Drop</div>" ++
            "<script>" ++
            "window.__dt=null;" ++
            "document.addEventListener('dragstart',e=>{if(e.dataTransfer)e.dataTransfer.setData('custom-type','Hello World');});" ++
            "document.addEventListener('dragover',e=>e.preventDefault());" ++
            "document.addEventListener('drop',e=>{e.preventDefault();window.__dt=e.dataTransfer?e.dataTransfer.getData('custom-type'):'';});" ++
            "</script>",
        ) catch {};
        page.dragAndDrop("#btn", "#drop") catch {};
        const res = page.evaluate("String(window.__dt)") catch "";
        checkCase(&passed, &failed, "should handle custom dataTransfer", std.mem.indexOf(u8, res, "Hello World") != null);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
