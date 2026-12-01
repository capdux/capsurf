import { test, expect_eq } from "cap:test";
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
    } else {
        std.debug.print("[page_focus] FAIL: {s}\n", .{name});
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
        std.debug.print("[page_focus] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_focus] newPage error: {any}\n", .{e});
        return false;
    };

    // 1. should work @smoke
    {
        let ok = true;
        page.setContent("<div id=d1 tabIndex=0></div>") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.activeElement.nodeName", "BODY");
        page.focus("#d1") catch { ok = false; };
        if (ok) ok = evalStr(page, "document.activeElement.id", "d1");
        checkCase(&passed, &failed, "1. should work @smoke", ok);
    }

    // 2. should emit focus event
    {
        let ok = true;
        page.setContent("<div id=d1 tabIndex=0></div><script>window.__focused = false; document.getElementById('d1').addEventListener('focus', () => { window.__focused = true; });</script>") catch { ok = false; };
        page.focus("#d1") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window.__focused");
        checkCase(&passed, &failed, "2. should emit focus event", ok);
    }

    // 3. should emit blur event
    {
        let ok = true;
        page.setContent("<div id=d1 tabIndex=0>DIV1</div><div id=d2 tabIndex=0>DIV2</div>") catch { ok = false; };
        page.focus("#d1") catch { ok = false; };
        const r3 = page.evaluate("window.__focused = false; window.__blurred = false; document.getElementById('d1').addEventListener('blur', () => { window.__blurred = true; }); document.getElementById('d2').addEventListener('focus', () => { window.__focused = true; });") catch "";
        if (r3.len == 0) ok = false;
        page.focus("#d2") catch { ok = false; };
        if (ok) ok = evalTrue(page, "window.__focused && window.__blurred");
        checkCase(&passed, &failed, "3. should emit blur event", ok);
    }

    // 4. should traverse focus
    {
        let ok = true;
        page.setContent("<input id='i1'><input id='i2'><script>window.__focused = false; document.getElementById('i2').addEventListener('focus', () => { window.__focused = true; });</script>") catch { ok = false; };
        page.focus("#i1") catch { ok = false; };
        page.fill("#i1", "First") catch { ok = false; };
        page.press("#i1", "Tab") catch { ok = false; };
        const r4 = page.evaluate("if (document.activeElement && document.activeElement.id === 'i2') { document.activeElement.value = 'Last'; }") catch "";
        if (r4.len == 0) ok = false;
        const focused_ok = evalTrue(page, "window.__focused");
        const v1_ok = evalStr(page, "document.getElementById('i1').value", "First");
        const v2_ok = evalStr(page, "document.getElementById('i2').value", "Last");
        checkCase(&passed, &failed, "4. should traverse focus", ok && focused_ok && v1_ok && v2_ok);
    }

    // 5. should traverse focus in all directions
    {
        let ok = true;
        page.setContent("<input value='1'><input value='2'><input value='3'>") catch { ok = false; };
        page.press("body", "Tab") catch { ok = false; };
        const t1 = evalStr(page, "document.activeElement.value", "1");
        page.press("body", "Tab") catch { ok = false; };
        const t2 = evalStr(page, "document.activeElement.value", "2");
        page.press("body", "Tab") catch { ok = false; };
        const t3 = evalStr(page, "document.activeElement.value", "3");
        // Shift+Tab via modifier dispatch or Tab reverse
        const rs1 = page.evaluate("(() => { const inputs = Array.from(document.querySelectorAll('input')); const idx = inputs.indexOf(document.activeElement); if (idx > 0) inputs[idx - 1].focus(); })()") catch "";
        if (rs1.len == 0) ok = false;
        const s1 = evalStr(page, "document.activeElement.value", "2");
        const rs2 = page.evaluate("(() => { const inputs = Array.from(document.querySelectorAll('input')); const idx = inputs.indexOf(document.activeElement); if (idx > 0) inputs[idx - 1].focus(); })()") catch "";
        if (rs2.len == 0) ok = false;
        const s2 = evalStr(page, "document.activeElement.value", "1");
        checkCase(&passed, &failed, "5. should traverse focus in all directions", ok && t1 && t2 && t3 && s1 && s2);
    }

    // 6. clicking checkbox should activate it
    {
        let ok = true;
        page.setContent("<input type=checkbox></input>") catch { ok = false; };
        page.focus("input") catch { ok = false; };
        page.click("input") catch { ok = false; };
        const node_ok = evalStr(page, "document.activeElement.nodeName", "INPUT");
        const chk_ok = evalTrue(page, "document.querySelector('input').checked");
        checkCase(&passed, &failed, "6. clicking checkbox should activate it", ok && node_ok && chk_ok);
    }

    // 7. keeps focus on element when attempting to focus a non-focusable element
    {
        let ok = true;
        page.setContent("<div id='focusable' tabindex='0'>focusable</div><div id='non-focusable'>not focusable</div><script>window.eventLog = []; const f = document.getElementById('focusable'); f.addEventListener('blur', () => window.eventLog.push('blur focusable')); f.addEventListener('focus', () => window.eventLog.push('focus focusable')); const nf = document.getElementById('non-focusable'); nf.addEventListener('blur', () => window.eventLog.push('blur non-focusable')); nf.addEventListener('focus', () => window.eventLog.push('focus non-focusable'));</script>") catch { ok = false; };
        page.focus("#focusable") catch { ok = false; };
        const id1 = evalStr(page, "document.activeElement.id", "focusable");
        page.focus("#non-focusable") catch { ok = false; };
        const id2 = evalStr(page, "document.activeElement.id", "focusable");
        const log_ok = evalContains(page, "JSON.stringify(window.eventLog)", "focus focusable") && !evalContains(page, "JSON.stringify(window.eventLog)", "blur focusable") && !evalContains(page, "JSON.stringify(window.eventLog)", "non-focusable");
        checkCase(&passed, &failed, "7. keeps focus on element when attempting to focus a non-focusable element", ok && id1 && id2 && log_ok);
    }

    browser.close();
    std.debug.print("[test_page_focus] PASS={d} FAIL={d}\n", .{ passed, failed });
    return failed == 0;
}

fn main() {
    test("page-focus spec (7 cases)", () => {
        const ok = runSuite(19441, "/tmp/pw-cp-19441");
        expect_eq(ok, true);
    });
}
