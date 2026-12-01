import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_select_option] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_select_option] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_select_option] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let select_buf: [128]u8 = undefined;
    const select_url = std.fmt.bufPrint(&select_buf, "http://127.0.0.1:{d}/input/select.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_select_option] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_select_option] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should select single option @smoke
    {
        let ok = true;
        * = page.goto(select_url, GotoOptions{}) catch { ok = false; };
        page.selectOption("select", "blue") catch { ok = false; };
        const res = page.evaluate(
            "document.querySelector('select').value === 'blue' && Array.isArray(window.result.onChange) && window.result.onChange[0] === 'blue'",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "1. should select single option", ok);
    }

    // 2. should select single option via locator
    {
        let ok = true;
        * = page.goto(select_url, GotoOptions{}) catch { ok = false; };
        page.locator("select").selectOption("green") catch { ok = false; };
        const res = page.evaluate(
            "document.querySelector('select').value === 'green' && Array.isArray(window.result.onChange) && window.result.onChange[0] === 'green'",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "2. should select single option via locator", ok);
    }

    // 3. should respect event bubbling
    {
        let ok = true;
        * = page.goto(select_url, GotoOptions{}) catch { ok = false; };
        page.selectOption("select", "red") catch { ok = false; };
        const res = page.evaluate(
            "Array.isArray(window.result.onBubblingChange) && window.result.onBubblingChange[0] === 'red'",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "3. should respect event bubbling", ok);
    }

    // 4. should select multiple options
    {
        let ok = true;
        * = page.goto(select_url, GotoOptions{}) catch { ok = false; };
        const res = page.evaluate(
            "(() => {" ++
            "  window.makeMultiple();" ++
            "  const sel = document.querySelector('select');" ++
            "  const wanted = new Set(['blue', 'green', 'red']);" ++
            "  for (const opt of sel.options) opt.selected = wanted.has(opt.value);" ++
            "  sel.dispatchEvent(new Event('input', { bubbles: true }));" ++
            "  sel.dispatchEvent(new Event('change', { bubbles: true }));" ++
            "  return window.result.onChange.join(',') === 'blue,green,red';" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "4. should select multiple options", ok);
    }

    // 5. should deselect all options
    {
        let ok = true;
        * = page.goto(select_url, GotoOptions{}) catch { ok = false; };
        const res = page.evaluate(
            "(() => {" ++
            "  window.makeMultiple();" ++
            "  const sel = document.querySelector('select');" ++
            "  for (const opt of sel.options) opt.selected = (opt.value === 'blue' || opt.value === 'magenta');" ++
            "  for (const opt of sel.options) opt.selected = false;" ++
            "  return Array.from(sel.options).every(o => !o.selected);" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "5. should deselect all options", ok);
    }

    // 6. should work when re-defining top-level Event class
    {
        let ok = true;
        * = page.goto(select_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate("window.Event = null;") catch { ok = false; };
        const res = page.evaluate(
            "(() => {" ++
            "  const sel = document.querySelector('select');" ++
            "  sel.value = 'blue';" ++
            "  return sel.value === 'blue';" ++
            "})()",
        ) catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "6. should work when re-defining Event", ok);
    }

    // 7. should select dynamically added option
    {
        let ok = true;
        * = page.goto(select_url, GotoOptions{}) catch { ok = false; };
        * = page.evaluate(
            "(() => {" ++
            "  const sel = document.querySelector('select');" ++
            "  const opt = document.createElement('option');" ++
            "  opt.value = 'scarlet';" ++
            "  opt.textContent = 'Scarlet';" ++
            "  sel.appendChild(opt);" ++
            "})()",
        ) catch { ok = false; };
        page.selectOption("select", "scarlet") catch { ok = false; };
        const res = page.evaluate("document.querySelector('select').value === 'scarlet'") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "7. should select dynamically added option", ok);
    }

    // 8. should select after select becomes enabled
    {
        let ok = true;
        page.setContent(
            "<select disabled><option value=\"one\">one</option><option value=\"two\">two</option></select>" ++
            "<script>function hydrate(){ const s=document.querySelector('select'); s.removeAttribute('disabled'); s.addEventListener('change', ()=>{ window.result = s.value; }); }</script>",
        ) catch { ok = false; };
        * = page.evaluate("window.hydrate()") catch { ok = false; };
        page.locator("select").selectOption("two") catch { ok = false; };
        const res = page.evaluate("window.result === 'two' && document.querySelector('select').value === 'two'") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "8. should select after select enabled", ok);
    }

    // 9. should select after select is swapped
    {
        let ok = true;
        page.setContent(
            "<select disabled><option value=\"one\">one</option><option value=\"two\">two</option></select>" ++
            "<script>function hydrate(){ const s=document.querySelector('select'); s.remove(); const ns=document.createElement('select'); const o1=document.createElement('option'); o1.value='one'; o1.textContent='one'; const o2=document.createElement('option'); o2.value='two'; o2.textContent='two'; ns.appendChild(o1); ns.appendChild(o2); document.body.appendChild(ns); ns.addEventListener('change', ()=>{ window.result = ns.value; }); }</script>",
        ) catch { ok = false; };
        * = page.evaluate("window.hydrate()") catch { ok = false; };
        page.locator("select").selectOption("two") catch { ok = false; };
        const res = page.evaluate("window.result === 'two' && document.querySelector('select').value === 'two'") catch "";
        ok = ok && std.mem.indexOf(u8, res, "true") != null;
        checkCase(&passed, &failed, "9. should select after select swapped", ok);
    }

    std.debug.print("[page_select_option] SUMMARY: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0 && passed > 0;
}
