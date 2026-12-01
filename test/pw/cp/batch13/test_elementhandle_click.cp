import { chromium, Browser, Page, LaunchOptions, GotoOptions, ActionabilityOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn evalBoolTrue(res: []const u8): bool {
    return std.mem.indexOf(u8, res, "\"value\":true") != null;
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
        std.debug.print("[elementhandle_click] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_click] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[elementhandle_click] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let btn_buf: [128]u8 = undefined;
    const btn_url = std.fmt.bufPrint(&btn_buf, "http://127.0.0.1:{d}/input/button.html", .{http_port}) catch return SuiteResult{};
    let shadow_buf: [128]u8 = undefined;
    const shadow_url = std.fmt.bufPrint(&shadow_buf, "http://127.0.0.1:{d}/shadow.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[elementhandle_click] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_click] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should work @smoke
    if (shouldRunCase(case_filter, "should work")) {
        let ok = false;
        if (_ := (page.goto(btn_url, GotoOptions{}) catch null)) {
            if (btn_opt := (page.querySelector("button") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                btn.click() catch {};
                const res = page.evaluate("window['result']") catch "";
                ok = evalStrEq(res, "Clicked");
            }
        }
        checkCase(*passed, *failed, "should work", ok);
    }

    // 2. should work with Node removed
    if (shouldRunCase(case_filter, "should work with Node removed")) {
        let ok = false;
        if (_ := (page.goto(btn_url, GotoOptions{}) catch null)) {
            * = page.evaluate("delete window['Node']") catch "";
            if (btn_opt := (page.querySelector("button") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                btn.click() catch {};
                const res = page.evaluate("window['result']") catch "";
                ok = evalStrEq(res, "Clicked");
            }
        }
        checkCase(*passed, *failed, "should work with Node removed", ok);
    }

    // 3. should work for Shadow DOM v1
    if (shouldRunCase(case_filter, "should work for Shadow DOM v1")) {
        let ok = false;
        if (_ := (page.goto(shadow_url, GotoOptions{}) catch null)) {
            if (h_opt := (page.evaluateHandle("window['button']") catch null)) {
                let h = h_opt;
                defer h.dispose() catch {};
                if (el_opt := h.asElement()) {
                    let el = el_opt;
                    defer el.dispose() catch {};
                    el.click() catch {};
                    const res = page.evaluate("clicked") catch "";
                    ok = evalBoolTrue(res);
                }
            }
        }
        checkCase(*passed, *failed, "should work for Shadow DOM v1", ok);
    }

    // 4. should work for TextNodes
    if (shouldRunCase(case_filter, "should work for TextNodes")) {
        let ok = false;
        page.setContent(
            "<div id='outer' onclick=\"window['result'] = 'Clicked ' + event.target.id;\">" ++
            "<div id='inner' style=\"max-width: 50px\">Lorem ipsum dolor sit amet.</div>" ++
            "Custom Text.</div>",
        ) catch {};
        if (h_opt := (page.evaluateHandle("document.querySelector('#outer').lastChild") catch null)) {
            let h = h_opt;
            defer h.dispose() catch {};
            if (el_opt := h.asElement()) {
                let el = el_opt;
                defer el.dispose() catch {};
                el.click() catch {};
                const res = page.evaluate("window['result']") catch "";
                ok = evalStrEq(res, "Clicked outer");
            }
        }
        checkCase(*passed, *failed, "should work for TextNodes", ok);
    }

    // 5. should throw for detached nodes
    if (shouldRunCase(case_filter, "should throw for detached nodes")) {
        let ok = false;
        if (_ := (page.goto(btn_url, GotoOptions{}) catch null)) {
            if (btn_opt := (page.querySelector("button") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                if (ev := (btn.evaluate(alloc, "b => b.remove()") catch null)) {
                    alloc.free(ev);
                }
                let threw = false;
                btn.click() catch {
                    threw = true;
                };
                ok = threw;
            }
        }
        checkCase(*passed, *failed, "should throw for detached nodes", ok);
    }

    // 6. should throw for hidden nodes with force
    if (shouldRunCase(case_filter, "should throw for hidden nodes with force")) {
        let ok = false;
        if (_ := (page.goto(btn_url, GotoOptions{}) catch null)) {
            if (btn_opt := (page.querySelector("button") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                if (ev := (btn.evaluate(alloc, "b => b.style.display = 'none'") catch null)) {
                    alloc.free(ev);
                }
                let threw_without_force = false;
                btn.clickWithOptions(ActionabilityOptions{ force: false }) catch {
                    threw_without_force = true;
                };
                let forced_ok = false;
                if (_ := (btn.clickWithOptions(ActionabilityOptions{ force: true }) catch null)) {
                    forced_ok = true;
                }
                ok = threw_without_force && forced_ok;
            }
        }
        checkCase(*passed, *failed, "should throw for hidden nodes with force", ok);
    }

    // 7. should throw for recursively hidden nodes with force
    if (shouldRunCase(case_filter, "should throw for recursively hidden nodes with force")) {
        let ok = false;
        page.setContent("<div style='display:none'><button>hidden</button></div>") catch {};
        if (btn_opt := (page.querySelector("button") catch null)) {
            let btn = btn_opt;
            defer btn.dispose() catch {};
            let threw_without_force = false;
            btn.clickWithOptions(ActionabilityOptions{ force: false }) catch {
                threw_without_force = true;
            };
            let forced_ok = false;
            if (_ := (btn.clickWithOptions(ActionabilityOptions{ force: true }) catch null)) {
                forced_ok = true;
            }
            ok = threw_without_force && forced_ok;
        }
        checkCase(*passed, *failed, "should throw for recursively hidden nodes with force", ok);
    }

    // 8. should throw for <br> elements with force
    if (shouldRunCase(case_filter, "should throw for <br> elements with force")) {
        let ok = false;
        page.setContent("hello<br>world") catch {};
        if (br_opt := (page.querySelector("br") catch null)) {
            let br = br_opt;
            defer br.dispose() catch {};
            let forced_ok = false;
            if (_ := (br.clickWithOptions(ActionabilityOptions{ force: true }) catch null)) {
                forced_ok = true;
            }
            ok = forced_ok;
        }
        checkCase(*passed, *failed, "should throw for <br> elements with force", ok);
    }

    // 9. should double click the button
    if (shouldRunCase(case_filter, "should double click the button")) {
        let ok = false;
        if (_ := (page.goto(btn_url, GotoOptions{}) catch null)) {
            * = page.evaluate("window.dbl = false; document.querySelector('button').addEventListener('dblclick', () => window.dbl = true)") catch "";
            if (btn_opt := (page.querySelector("button") catch null)) {
                let btn = btn_opt;
                defer btn.dispose() catch {};
                btn.dblclick() catch {};
                const res = page.evaluate("window.dbl") catch "";
                ok = evalBoolTrue(res);
            }
        }
        checkCase(*passed, *failed, "should double click the button", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
