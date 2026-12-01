import { chromium, Browser, Page, LaunchOptions } from "playwright";

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn evalStr(page: *Page, expr: []const u8, expected: []const u8): bool {
    let pat_buf: [256]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"value\":\"{s}\"", .{expected}) catch return false;
    return evalContains(page, expr, pat);
}

fn evalTrue(page: *Page, expr: []const u8): bool {
    return evalContains(page, expr, "\"value\":true");
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_fill] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_fill] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_fill] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_fill] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should fill textarea @smoke
    {
        let ok = true;
        page.setContent("<textarea></textarea><script>window.result = ''; document.querySelector('textarea').addEventListener('input', e => window.result = e.target.value);</script>") catch { ok = false; };
        page.fill("textarea", "some value") catch { ok = false; };
        if (ok) ok = evalStr(page, "window.result", "some value");
        checkCase(&passed, &failed, "1. should fill textarea @smoke", ok);
    }

    // 2. should fill input
    {
        let ok = true;
        page.setContent("<input><script>window.result = ''; document.querySelector('input').addEventListener('input', e => window.result = e.target.value);</script>") catch { ok = false; };
        page.fill("input", "some value") catch { ok = false; };
        if (ok) ok = evalStr(page, "window.result", "some value");
        checkCase(&passed, &failed, "2. should fill input", ok);
    }

    // 3. should throw on unsupported inputs
    {
        let ok = true;
        const bad_types: [7][]const u8 = [ "button", "checkbox", "file", "image", "radio", "reset", "submit" ];
        for (t of bad_types) {
            let html_buf: [128]u8 = undefined;
            const html = std.fmt.bufPrint(&html_buf, "<input type='{s}'>", .{t}) catch { ok = false; break; };
            page.setContent(html) catch { ok = false; break; };
            let threw = false;
            page.fill("input", "") catch { threw = true; };
            if (!threw) {
                ok = false;
                break;
            }
        }
        checkCase(&passed, &failed, "3. should throw on unsupported inputs", ok);
    }

    // 4. should fill different input types
    {
        let ok = true;
        const types: [5][]const u8 = [ "password", "search", "tel", "text", "url" ];
        for (t of types) {
            let html_buf: [192]u8 = undefined;
            const html = std.fmt.bufPrint(&html_buf, "<input type='{s}'><script>window.result='';document.querySelector('input').addEventListener('input',e=>window.result=e.target.value);</script>", .{t}) catch { ok = false; break; };
            page.setContent(html) catch { ok = false; break; };
            let val_buf: [64]u8 = undefined;
            const val = std.fmt.bufPrint(&val_buf, "text {s}", .{t}) catch { ok = false; break; };
            page.fill("input", val) catch { ok = false; break; };
            if (!evalStr(page, "window.result", val)) {
                ok = false;
                break;
            }
        }
        checkCase(&passed, &failed, "4. should fill different input types", ok);
    }

    // 5. should fill range input
    {
        let ok = true;
        page.setContent("<input type=range min=0 max=100 value=50>") catch { ok = false; };
        page.fill("input", "42") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "42");
        let threw = false;
        page.fill("input", "foo") catch { threw = true; };
        if (!threw) ok = false;
        checkCase(&passed, &failed, "5. should fill range input & reject malformed", ok);
    }

    // 6. should fill color input
    {
        let ok = true;
        page.setContent("<input type=color value='#e66465'>") catch { ok = false; };
        page.fill("input", "#aaaaaa") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "#aaaaaa");
        let threw = false;
        page.fill("input", "badvalue") catch { threw = true; };
        if (!threw) ok = false;
        checkCase(&passed, &failed, "6. should fill color input & reject malformed", ok);
    }

    // 7. should fill number input
    {
        let ok = true;
        page.setContent("<input type=number>") catch { ok = false; };
        page.fill("input", "42") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('input').value", "42");
        let threw = false;
        page.fill("input", "abc") catch { threw = true; };
        if (!threw) ok = false;
        checkCase(&passed, &failed, "7. should fill number input & reject malformed", ok);
    }

    // 8. should throw on readonly and disabled
    {
        let ok = true;
        page.setContent("<input readonly>") catch { ok = false; };
        let threw_ro = false;
        page.fill("input", "x") catch { threw_ro = true; };
        if (!threw_ro) ok = false;

        page.setContent("<input disabled>") catch { ok = false; };
        let threw_dis = false;
        page.fill("input", "x") catch { threw_dis = true; };
        if (!threw_dis) ok = false;
        checkCase(&passed, &failed, "8. should throw on readonly and disabled", ok);
    }

    // 9. should fill contenteditable
    {
        let ok = true;
        page.setContent("<div id='ce' contenteditable='true'></div>") catch { ok = false; };
        page.fill("#ce", "editable text") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.getElementById('ce').textContent", "editable text");
        checkCase(&passed, &failed, "9. should fill contenteditable", ok);
    }

    std.debug.print("[page_fill] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
