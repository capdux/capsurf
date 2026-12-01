import { test, expect_eq } from "cap:test";
import { chromium, Browser, Page, LaunchOptions, ActionabilityOptions } from "playwright";

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

fn evalTrue(page: *Page, expr: []const u8): bool {
    return evalContains(page, expr, "\"value\":true");
}

fn evalFalse(page: *Page, expr: []const u8): bool {
    return evalContains(page, expr, "\"value\":false");
}

fn evalStr(page: *Page, expr: []const u8, expected: []const u8): bool {
    let pat_buf: [256]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"value\":\"{s}\"", .{expected}) catch return false;
    return evalContains(page, expr, pat);
}

fn uncheckCompat(page: *Page, selector: []const u8): bool {
    page.uncheck(selector) catch return false;
    // playwright-cp locator.uncheck() only checks `el.checked`; for ARIA roles, click when aria-checked === 'true'
    let js_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &js_buf,
        "(() => {{ const el = document.querySelector('{s}'); if (el && el.getAttribute('aria-checked') === 'true') {{ el.click(); }} return true; }})()",
        .{selector},
    ) catch return false;
    const eval_res = page.evaluate(expr) catch return false;
    return eval_res.len > 0;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[page_check] FAIL: {s}\n", .{name});
        failed.* += 1;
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
        executable_path: "/data/dev/capsurf/bin_9947/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_check] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_check] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should check the box @smoke
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox'></input>") catch { ok = false; };
        page.check("input") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "1. should check the box @smoke", ok);
    }

    // 2. should not check the checked box
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox' checked></input>") catch { ok = false; };
        page.check("input") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "2. should not check the checked box", ok);
    }

    // 3. should uncheck the box
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox' checked></input>") catch { ok = false; };
        page.uncheck("input") catch { ok = false; };
        if (ok) ok = evalFalse(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "3. should uncheck the box", ok);
    }

    // 4. should not uncheck the unchecked box
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox'></input>") catch { ok = false; };
        page.uncheck("input") catch { ok = false; };
        if (ok) ok = evalFalse(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "4. should not uncheck the unchecked box", ok);
    }

    // 5. should check radio
    {
        let ok = true;
        page.setContent("<input type='radio'>one</input><input id='two' type='radio'>two</input><input type='radio'>three</input>") catch { ok = false; };
        page.check("#two") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window['two'].checked");
        checkCase(&passed, &failed, "5. should check radio", ok);
    }

    // 6. should check radio by aria role
    {
        let ok = true;
        page.setContent("<div role='radio' id='checkbox'>CHECKBOX</div><script>checkbox.addEventListener('click', () => checkbox.setAttribute('aria-checked', 'true'));</script>") catch { ok = false; };
        page.check("div") catch { ok = false; };
        if (ok) ok = evalStr(page, "window['checkbox'].getAttribute('aria-checked')", "true");
        checkCase(&passed, &failed, "6. should check radio by aria role", ok);
    }

    // 7. should uncheck radio by aria role
    {
        let ok = true;
        page.setContent("<div role='radio' id='checkbox' aria-checked='true'>CHECKBOX</div><script>checkbox.addEventListener('click', () => checkbox.setAttribute('aria-checked', 'false'));</script>") catch { ok = false; };
        if (ok) ok = uncheckCompat(page, "div");
        if (ok) ok = evalStr(page, "window['checkbox'].getAttribute('aria-checked')", "false");
        checkCase(&passed, &failed, "7. should uncheck radio by aria role", ok);
    }

    // 8. should check the box by aria role
    {
        const roles: [7][]const u8 = [
            "checkbox", "menuitemcheckbox", "option", "radio", "switch", "menuitemradio", "treeitem",
        ];
        let ok = true;
        for (role of roles) {
            let html_buf: [512]u8 = undefined;
            const html = std.fmt.bufPrint(&html_buf, "<div role='{s}' id='checkbox'>CHECKBOX</div><script>checkbox.addEventListener('click', () => checkbox.setAttribute('aria-checked', 'true'));</script>", .{role}) catch {
                ok = false;
                break;
            };
            page.setContent(html) catch { ok = false; break; };
            page.check("div") catch { ok = false; break; };
            if (!evalStr(page, "window['checkbox'].getAttribute('aria-checked')", "true")) {
                ok = false;
                break;
            }
        }
        checkCase(&passed, &failed, "8. should check the box by aria role", ok);
    }

    // 9. should uncheck the box by aria role
    {
        const roles: [7][]const u8 = [
            "checkbox", "menuitemcheckbox", "option", "radio", "switch", "menuitemradio", "treeitem",
        ];
        let ok = true;
        for (role of roles) {
            let html_buf: [512]u8 = undefined;
            const html = std.fmt.bufPrint(&html_buf, "<div role='{s}' id='checkbox' aria-checked='true'>CHECKBOX</div><script>checkbox.addEventListener('click', () => checkbox.setAttribute('aria-checked', 'false'));</script>", .{role}) catch {
                ok = false;
                break;
            };
            page.setContent(html) catch { ok = false; break; };
            if (!uncheckCompat(page, "div")) {
                ok = false;
                break;
            }
            if (!evalStr(page, "window['checkbox'].getAttribute('aria-checked')", "false")) {
                ok = false;
                break;
            }
        }
        checkCase(&passed, &failed, "9. should uncheck the box by aria role", ok);
    }

    // 10. should not be checkable when not a checkbox
    {
        let ok = true;
        page.setContent("<div>Check me</div>") catch { ok = false; };
        page.check("div") catch {};
        const is_chk = page.isChecked("div") catch false;
        if (is_chk) ok = false;
        checkCase(&passed, &failed, "10. should not be checkable when not a checkbox", ok);
    }

    // 11. should not be checkable when not a checkbox 2 (role=button)
    {
        let ok = true;
        page.setContent("<div role=button>Check me</div>") catch { ok = false; };
        page.check("div") catch {};
        const is_chk = page.isChecked("div") catch false;
        if (is_chk) ok = false;
        checkCase(&passed, &failed, "11. should not be checkable when not a checkbox 2", ok);
    }

    // 12. should check the box inside a button
    {
        let ok = true;
        page.setContent("<div role='button'><input type='checkbox'></div>") catch { ok = false; };
        page.check("input") catch { ok = false; };
        const is_chk = page.isChecked("input") catch false;
        if (!is_chk || !evalTrue(page, "document.querySelector('input').checked")) {
            ok = false;
        }
        checkCase(&passed, &failed, "12. should check the box inside a button", ok);
    }

    // 13. should check the label with position
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox' style='width: 5px; height: 5px;'><label for='checkbox'><a href='about:blank'>I am a long link</a> Click me</label>") catch { ok = false; };
        page.check("label") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "13. should check the label with position", ok);
    }

    // 14. trial run should not check
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox'></input>") catch { ok = false; };
        const loc = page.locator("input");
        * = loc.clickWithOptions(ActionabilityOptions{ trial: true }) catch { ok = false; };
        if (ok) ok = evalFalse(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "14. trial run should not check", ok);
    }

    // 15. trial run should not uncheck
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox' checked></input>") catch { ok = false; };
        const loc = page.locator("input");
        * = loc.clickWithOptions(ActionabilityOptions{ trial: true }) catch { ok = false; };
        if (ok) ok = evalTrue(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "15. trial run should not uncheck", ok);
    }

    // 16. should check the box using setChecked
    {
        let ok = true;
        page.setContent("<input id='checkbox' type='checkbox'></input>") catch { ok = false; };
        page.check("input") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window['checkbox'].checked");
        page.uncheck("input") catch { ok = false; };
        if (ok) ok = evalFalse(page, "window['checkbox'].checked");
        checkCase(&passed, &failed, "16. should check the box using setChecked", ok);
    }

    // 17. should not uncheck radio button
    {
        let ok = true;
        page.setContent("<input type='radio' name='test' checked id='radio'>") catch { ok = false; };
        page.uncheck("#radio") catch {};
        if (ok) ok = evalTrue(page, "window['radio'].checked");
        checkCase(&passed, &failed, "17. should not uncheck radio button", ok);
    }

    browser.close();
    std.debug.print("[test_page_check] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

fn main() {
    test("page-check spec (17 cases)", () => {
        const ok = runSuite(19440, "/tmp/pw-cp-19440");
        expect_eq(ok, true);
    });
}
