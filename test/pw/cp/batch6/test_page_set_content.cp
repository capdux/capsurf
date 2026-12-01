import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_set_content] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_set_content] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_set_content] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let img_buf: [128]u8 = undefined;
    const img_url = std.fmt.bufPrint(&img_buf, "http://127.0.0.1:{d}/img.png", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_set_content] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_set_content] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should work @smoke
    {
        let ok = true;
        page.setContent("<div>hello</div>") catch { ok = false; };
        const c = page.content();
        const dom_res = page.evaluate("document.querySelector('div') ? document.querySelector('div').textContent : ''") catch "";
        ok = ok && std.mem.indexOf(u8, c, "<div>hello</div>") != null && std.mem.indexOf(u8, dom_res, "hello") != null;
        checkCase(&passed, &failed, "1. should work", ok);
    }

    // 2. should work with doctype
    {
        let ok = true;
        page.setContent("<!DOCTYPE html><div>hello</div>") catch { ok = false; };
        const c = page.content();
        const dom_res = page.evaluate("document.querySelector('div') ? document.querySelector('div').textContent : ''") catch "";
        ok = ok && std.mem.indexOf(u8, c, "<!DOCTYPE html>") != null && std.mem.indexOf(u8, dom_res, "hello") != null;
        checkCase(&passed, &failed, "2. should work with doctype", ok);
    }

    // 3. should work with HTML 4 doctype
    {
        let ok = true;
        const html4 = "<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\"><div>hello</div>";
        page.setContent(html4) catch { ok = false; };
        const c = page.content();
        const dom_res = page.evaluate("document.querySelector('div') ? document.querySelector('div').textContent : ''") catch "";
        ok = ok && std.mem.indexOf(u8, c, "HTML 4.01") != null && std.mem.indexOf(u8, dom_res, "hello") != null;
        checkCase(&passed, &failed, "3. should work with HTML 4 doctype", ok);
    }

    // 4. should load img resource in setContent
    {
        let ok = true;
        let html_buf: [256]u8 = undefined;
        const html = std.fmt.bufPrint(&html_buf, "<img src=\"{s}\"></img>", .{img_url}) catch "";
        page.setContent(html) catch { ok = false; };
        const dom_res = page.evaluate("Boolean(document.querySelector('img'))") catch "";
        ok = ok && std.mem.indexOf(u8, dom_res, "true") != null;
        checkCase(&passed, &failed, "4. should work with img resource", ok);
    }

    // 5. should work fast enough (20x setContent)
    {
        let ok = true;
        let i: u32 = 0;
        while (i < 20) : (i += 1) {
            page.setContent("<div>yo</div>") catch {
                ok = false;
                break;
            };
        }
        const dom_res = page.evaluate("document.querySelector('div') ? document.querySelector('div').textContent : ''") catch "";
        ok = ok && std.mem.indexOf(u8, dom_res, "yo") != null;
        checkCase(&passed, &failed, "5. should work fast enough (20x)", ok);
    }

    // 6. should work with tricky content (\x7F)
    {
        let ok = true;
        page.setContent("<div>hello world</div>\x7f") catch { ok = false; };
        const dom_res = page.evaluate("document.querySelector('div').textContent === 'hello world'") catch "";
        ok = ok && std.mem.indexOf(u8, dom_res, "true") != null;
        checkCase(&passed, &failed, "6. should work with tricky content", ok);
    }

    // 7. should work with accents
    {
        let ok = true;
        page.setContent("<div>aberración</div>") catch { ok = false; };
        const dom_res = page.evaluate("document.querySelector('div').textContent === 'aberración'") catch "";
        ok = ok && std.mem.indexOf(u8, dom_res, "true") != null;
        checkCase(&passed, &failed, "7. should work with accents", ok);
    }

    // 8. should work with emojis
    {
        let ok = true;
        page.setContent("<div>🐥</div>") catch { ok = false; };
        const dom_res = page.evaluate("document.querySelector('div').textContent === '🐥'") catch "";
        ok = ok && std.mem.indexOf(u8, dom_res, "true") != null;
        checkCase(&passed, &failed, "8. should work with emojis", ok);
    }

    // 9. should work with newline
    {
        let ok = true;
        page.setContent("<div>\n</div>") catch { ok = false; };
        const dom_res = page.evaluate("document.querySelector('div').textContent === '\\n'") catch "";
        ok = ok && std.mem.indexOf(u8, dom_res, "true") != null;
        checkCase(&passed, &failed, "9. should work with newline", ok);
    }

    // 10. should support iframe in setContent
    {
        let ok = true;
        page.setContent("<iframe src=\"about:blank\"></iframe>") catch { ok = false; };
        const dom_res = page.evaluate("Boolean(document.querySelector('iframe'))") catch "";
        ok = ok && std.mem.indexOf(u8, dom_res, "true") != null;
        checkCase(&passed, &failed, "10. should support iframe in setContent", ok);
    }

    std.debug.print("[page_set_content] SUMMARY: {d} passed, {d} failed\n", .{ passed, failed });
    return failed == 0 && passed > 0;
}
