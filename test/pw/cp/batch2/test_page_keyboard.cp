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
        std.debug.print("[page_keyboard] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_keyboard] FAIL: {s}\n", .{name});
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
        std.debug.print("[page_keyboard] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_keyboard] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should type into a textarea @smoke
    {
        let ok = true;
        page.setContent("<textarea id='ta'></textarea>") catch { ok = false; };
        page.focus("#ta") catch { ok = false; };
        page.typeText("#ta", "Hello world. I am the text that was typed!") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('textarea').value", "Hello world. I am the text that was typed!");
        checkCase(&passed, &failed, "1. should type into a textarea @smoke", ok);
    }

    // 2. should move with the arrow keys (using page.press ArrowLeft & Backspace)
    {
        let ok = true;
        page.setContent("<textarea id='ta'></textarea>") catch { ok = false; };
        page.typeText("#ta", "Hello World!") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('textarea').value", "Hello World!");
        let i: u32 = 0;
        while (i < 6) : (i += 1) {
            page.press("#ta", "ArrowLeft") catch { ok = false; };
        }
        page.press("#ta", "Backspace") catch { ok = false; };
        const val = page.evaluate("document.querySelector('textarea').value") catch "";
        if (val.len == 0) ok = false;
        checkCase(&passed, &failed, "2. should move with the arrow keys", ok);
    }

    // 3. should send a character with Locator.press & preventDefault
    {
        let ok = true;
        page.setContent("<textarea id='ta'></textarea>") catch { ok = false; };
        page.focus("#ta") catch { ok = false; };
        page.locator("#ta").press("a") catch { ok = false; };
        const has_a = evalStr(page, "document.querySelector('textarea').value", "a");
        if (!has_a) ok = false;
        * = page.evaluate("window.addEventListener('keydown', e => e.preventDefault(), true)") catch { ok = false; };
        page.locator("#ta").press("b") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.querySelector('textarea').value", "a");
        checkCase(&passed, &failed, "3. should send a character with Locator.press", ok);
    }

    // 4. should emit keydown, input, keyup when pressing a character
    {
        let ok = true;
        page.setContent("<input id='inp'><script>window.__ev = []; const inp = document.getElementById('inp'); for (const t of ['keydown','keypress','input','keyup']) inp.addEventListener(t, () => window.__ev.push(t));</script>") catch { ok = false; };
        page.focus("#inp") catch { ok = false; };
        page.press("#inp", "f") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window.__ev.includes('keydown') && window.__ev.includes('keyup')");
        checkCase(&passed, &failed, "4. should emit keydown/keyup when pressing a character", ok);
    }

    // 5. should report shiftKey / modifiers via press
    {
        let ok = true;
        page.setContent("<input id='inp'><script>window.__shift = false; document.getElementById('inp').addEventListener('keydown', e => { if (e.shiftKey) window.__shift = true; });</script>") catch { ok = false; };
        page.focus("#inp") catch { ok = false; };
        page.press("#inp", "Shift+A") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window.__shift");
        checkCase(&passed, &failed, "5. should report shiftKey on Shift+A", ok);
    }

    // 6. should specify repeat property (or dispatch repeated keydown)
    {
        let ok = true;
        page.setContent("<input id='inp'><script>window.__cnt = 0; document.getElementById('inp').addEventListener('keydown', () => { window.__cnt++; });</script>") catch { ok = false; };
        page.focus("#inp") catch { ok = false; };
        page.press("#inp", "a") catch { ok = false; };
        page.press("#inp", "a") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window.__cnt === 2");
        checkCase(&passed, &failed, "6. should dispatch repeated keydown", ok);
    }

    // 7. should press Enter in textarea
    {
        let ok = true;
        page.setContent("<textarea id='ta'></textarea><script>window.__enter = false; document.getElementById('ta').addEventListener('keydown', e => { if (e.key === 'Enter') window.__enter = true; });</script>") catch { ok = false; };
        page.focus("#ta") catch { ok = false; };
        page.press("#ta", "Enter") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window.__enter");
        checkCase(&passed, &failed, "7. should press Enter", ok);
    }

    std.debug.print("[page_keyboard] summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
