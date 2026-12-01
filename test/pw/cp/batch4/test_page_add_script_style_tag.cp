import { chromium, Browser, Page, Response, LaunchOptions, GotoOptions, ScriptTagOptions, StyleTagOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

const _keep_resp = @sizeOf(Response);

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_add_script_style_tag] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_add_script_style_tag] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_add_script_style_tag] MiniHttpServer failed on port {d}\n", .{http_port});
        return false;
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return false;
    let js_buf: [128]u8 = undefined;
    const js_url = std.fmt.bufPrint(&js_buf, "http://127.0.0.1:{d}/injected.js", .{http_port}) catch return false;
    let css_buf: [128]u8 = undefined;
    const css_url = std.fmt.bufPrint(&css_buf, "http://127.0.0.1:{d}/injected.css", .{http_port}) catch return false;
    let csp_buf: [128]u8 = undefined;
    const csp_url = std.fmt.bufPrint(&csp_buf, "http://127.0.0.1:{d}/csp.html", .{http_port}) catch return false;

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_add_script_style_tag] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_add_script_style_tag] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. addScriptTag with content
    {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        * = page.addScriptTag(ScriptTagOptions{ content: "window.__injected = 35;" }) catch { ok = false; };
        ok = ok && evalContains(page, "window.__injected", "\"value\":35");
        checkCase(&passed, &failed, "1. addScriptTag content", ok);
    }

    // 2. addScriptTag with url
    {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        * = page.addScriptTag(ScriptTagOptions{ url: js_url }) catch { ok = false; };
        let tries: u32 = 0;
        let got = false;
        while (tries < 20) : (tries += 1) {
            if (evalContains(page, "window.__injected", "\"value\":42")) {
                got = true;
                break;
            }
            page.waitForTimeout(20) catch {};
        }
        checkCase(&passed, &failed, "2. addScriptTag url", ok && got);
    }

    // 3. addStyleTag with content
    {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        * = page.addStyleTag(StyleTagOptions{ content: "body { background-color: rgb(0, 128, 0); }" }) catch { ok = false; };
        ok = ok && evalContains(page, "getComputedStyle(document.body).backgroundColor", "rgb(0, 128, 0)");
        checkCase(&passed, &failed, "3. addStyleTag content", ok);
    }

    // 4. addStyleTag with url
    {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = true;
        * = page.addStyleTag(StyleTagOptions{ url: css_url }) catch { ok = false; };
        let tries: u32 = 0;
        let got = false;
        while (tries < 20) : (tries += 1) {
            if (evalContains(page, "getComputedStyle(document.body).backgroundColor", "rgb(255, 0, 0)")) {
                got = true;
                break;
            }
            page.waitForTimeout(20) catch {};
        }
        checkCase(&passed, &failed, "4. addStyleTag url", ok && got);
    }

    // 5. addScriptTag blocked by CSP
    {
        * = page.goto(csp_url, GotoOptions{}) catch {};
        let threw = false;
        * = page.addScriptTag(ScriptTagOptions{ content: "window.__csp_blocked = 99;" }) catch { threw = true; };
        const not_executed = !evalContains(page, "window.__csp_blocked", "\"value\":99");
        checkCase(&passed, &failed, "5. addScriptTag blocked by CSP", threw && not_executed);
    }

    // 6. addStyleTag blocked by CSP
    {
        * = page.goto(csp_url, GotoOptions{}) catch {};
        let threw = false;
        * = page.addStyleTag(StyleTagOptions{ content: "body { background-color: rgb(1, 2, 3); }" }) catch { threw = true; };
        const not_applied = !evalContains(page, "getComputedStyle(document.body).backgroundColor", "rgb(1, 2, 3)");
        checkCase(&passed, &failed, "6. addStyleTag blocked by CSP", threw && not_applied);
    }

    std.debug.print("[page_add_script_style_tag] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
