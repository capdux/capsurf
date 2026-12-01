import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn evalStrEq(res: []const u8, expected: []const u8): bool {
    let pat_buf: [256]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"value\":\"{s}\"", .{expected}) catch return false;
    return std.mem.indexOf(u8, res, pat) != null;
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[elementhandle_misc] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_misc] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[elementhandle_misc] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let scroll_buf: [128]u8 = undefined;
    const scroll_url = std.fmt.bufPrint(&scroll_buf, "http://127.0.0.1:{d}/input/scrollable.html", .{http_port}) catch return SuiteResult{};
    let ta_buf: [128]u8 = undefined;
    const ta_url = std.fmt.bufPrint(&ta_buf, "http://127.0.0.1:{d}/input/textarea.html", .{http_port}) catch return SuiteResult{};
    let btn_buf: [128]u8 = undefined;
    const btn_url = std.fmt.bufPrint(&btn_buf, "http://127.0.0.1:{d}/input/button.html", .{http_port}) catch return SuiteResult{};
    let sel_buf: [128]u8 = undefined;
    const select_url = std.fmt.bufPrint(&sel_buf, "http://127.0.0.1:{d}/input/select.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[elementhandle_misc] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_misc] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should hover
    if (shouldRunCase(case_filter, "should hover")) {
        let ok = false;
        if (_ := (page.goto(scroll_url, GotoOptions{}) catch null)) {
            if (btn_opt := (page.querySelector("#button-6") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                btn.hover() catch {};
                const res = page.evaluate("document.querySelector('button:hover') ? document.querySelector('button:hover').id : ''") catch "";
                ok = evalStrEq(res, "button-6");
            }
        }
        checkCase(*passed, *failed, "should hover", ok);
    }

    // 2. should hover when Node is removed
    if (shouldRunCase(case_filter, "should hover when Node is removed")) {
        let ok = false;
        if (_ := (page.goto(scroll_url, GotoOptions{}) catch null)) {
            * = page.evaluate("delete window['Node']") catch "";
            if (btn_opt := (page.querySelector("#button-6") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                btn.hover() catch {};
                const res = page.evaluate("document.querySelector('button:hover') ? document.querySelector('button:hover').id : ''") catch "";
                ok = evalStrEq(res, "button-6");
            }
        }
        checkCase(*passed, *failed, "should hover when Node is removed", ok);
    }

    // 3. should fill input
    if (shouldRunCase(case_filter, "should fill input")) {
        let ok = false;
        if (_ := (page.goto(ta_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector("input") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                el.fill("some value") catch {};
                const res = page.evaluate("window['result']") catch "";
                ok = evalStrEq(res, "some value");
            }
        }
        checkCase(*passed, *failed, "should fill input", ok);
    }

    // 4. should fill input when Node is removed
    if (shouldRunCase(case_filter, "should fill input when Node is removed")) {
        let ok = false;
        if (_ := (page.goto(ta_url, GotoOptions{}) catch null)) {
            * = page.evaluate("delete window['Node']") catch "";
            if (el_opt := (page.querySelector("input") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                el.fill("some value") catch {};
                const res = page.evaluate("window['result']") catch "";
                ok = evalStrEq(res, "some value");
            }
        }
        checkCase(*passed, *failed, "should fill input when Node is removed", ok);
    }

    // 5. should check the box
    if (shouldRunCase(case_filter, "should check the box")) {
        let ok = false;
        page.setContent("<input id='checkbox' type='checkbox'></input>") catch {};
        if (el_opt := (page.querySelector("#checkbox") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            el.check() catch {};
            ok = el.isChecked() catch false;
        }
        checkCase(*passed, *failed, "should check the box", ok);
    }

    // 6. should check the box using setChecked
    if (shouldRunCase(case_filter, "should check the box using setChecked")) {
        let ok = false;
        page.setContent("<input id='checkbox' type='checkbox'></input>") catch {};
        if (el_opt := (page.querySelector("#checkbox") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            el.setChecked(true) catch {};
            const c1 = el.isChecked() catch false;
            el.setChecked(false) catch {};
            const c2 = el.isChecked() catch true;
            ok = c1 && !c2;
        }
        checkCase(*passed, *failed, "should check the box using setChecked", ok);
    }

    // 7. should uncheck the box
    if (shouldRunCase(case_filter, "should uncheck the box")) {
        let ok = false;
        page.setContent("<input id='checkbox' type='checkbox' checked></input>") catch {};
        if (el_opt := (page.querySelector("#checkbox") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            el.uncheck() catch {};
            ok = !(el.isChecked() catch true);
        }
        checkCase(*passed, *failed, "should uncheck the box", ok);
    }

    // 8. should select single option
    if (shouldRunCase(case_filter, "should select single option")) {
        let ok = false;
        if (_ := (page.goto(select_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector("select") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                el.selectOption("blue") catch {};
                const r_in = page.evaluate("window.result.onInput.join(',')") catch "";
                const r_ch = page.evaluate("window.result.onChange.join(',')") catch "";
                let iv_ok = false;
                if (iv := (el.inputValue(alloc) catch null)) {
                    defer alloc.free(iv);
                    iv_ok = std.mem.eql(u8, iv, "blue");
                }
                ok = evalStrEq(r_in, "blue") && evalStrEq(r_ch, "blue") && iv_ok;
            }
        }
        checkCase(*passed, *failed, "should select single option", ok);
    }

    // 9. should focus a button
    if (shouldRunCase(case_filter, "should focus a button")) {
        let ok = false;
        if (_ := (page.goto(btn_url, GotoOptions{}) catch null)) {
            if (btn_opt := (page.querySelector("button") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                btn.focus() catch {};
                if (res := (btn.evaluate(alloc, "b => document.activeElement === b") catch null)) {
                    defer alloc.free(res);
                    ok = std.mem.eql(u8, res, "true");
                }
            }
        }
        checkCase(*passed, *failed, "should focus a button", ok);
    }

    // 10. should allow disposing twice
    if (shouldRunCase(case_filter, "should allow disposing twice")) {
        let ok = false;
        page.setContent("<section>39</section>") catch {};
        if (el_opt := (page.querySelector("section") catch null)) {
            let el = el_opt;
            const d1_ok = if (_ := (el.dispose() catch null)) true else false;
            const d2_ok = if (_ := (el.dispose() catch null)) true else false;
            ok = d1_ok && d2_ok;
        }
        checkCase(*passed, *failed, "should allow disposing twice", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
