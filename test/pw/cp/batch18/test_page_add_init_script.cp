import { chromium, Browser, Page, LaunchOptions, GotoOptions, ScriptTagOptions, InitScriptOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

@c {
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fwrite(ptr: [*]const u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
    fn unlink(path: [*:0]const u8): i32;
}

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
        std.debug.print("[page_add_init_script] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_add_init_script] FAIL: {s}\n", .{name});
    }
}

fn evalContains(page: *Page, expr: []const u8, needle: []const u8): bool {
    const res = page.evaluate(expr) catch return false;
    return std.mem.indexOf(u8, res, needle) != null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[page_add_init_script] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let tamper_buf: [128]u8 = undefined;
    const tamper_url = std.fmt.bufPrint(&tamper_buf, "http://127.0.0.1:{d}/tamperable.html", .{http_port}) catch return SuiteResult{};
    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};
    let csp_buf: [128]u8 = undefined;
    const csp_url = std.fmt.bufPrint(&csp_buf, "http://127.0.0.1:{d}/csp-empty.html", .{http_port}) catch return SuiteResult{};
    let frame_buf: [128]u8 = undefined;
    const frame_url = std.fmt.bufPrint(&frame_buf, "http://127.0.0.1:{d}/frames/one-frame.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_add_init_script] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    // 1. should evaluate before anything else on the page
    if (shouldRunCase(case_filter, "should evaluate before anything else on the page")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window['injected'] = 123;") catch {};
        * = page.goto(tamper_url, GotoOptions{}) catch {};
        const ok = evalContains(page, "window['result']", "123");
        checkCase(&passed, &failed, "should evaluate before anything else on the page", ok);
    }

    // 2. should work with a path
    if (shouldRunCase(case_filter, "should work with a path")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        const script_bytes: []const u8 = "window['injected'] = 123;";
        let wrote = false;
        if (fp := fopen("/tmp/pw-add-init-script-path.js", "w")) {
            * = fwrite(script_bytes.ptr, 1, script_bytes.len, fp);
            * = fclose(fp);
            wrote = true;
        }
        defer * = unlink("/tmp/pw-add-init-script-path.js");
        let ok = false;
        if (wrote) {
            if (disp_opt := (page.addInitScriptFromPath("/tmp/pw-add-init-script-path.js") catch null)) {
                let disp = disp_opt;
                defer disp.dispose() catch {};
                * = page.goto(tamper_url, GotoOptions{}) catch {};
                ok = evalContains(page, "window['result']", "123");
            }
        }
        checkCase(&passed, &failed, "should work with a path", ok);
    }

    // 3. should work with content @smoke
    if (shouldRunCase(case_filter, "should work with content @smoke")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window['injected'] = 123") catch {};
        * = page.goto(tamper_url, GotoOptions{}) catch {};
        const ok = evalContains(page, "window['result']", "123");
        checkCase(&passed, &failed, "should work with content @smoke", ok);
    }

    // 4. should throw without path and content
    if (shouldRunCase(case_filter, "should throw without path and content")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let threw = false;
        * = page.addInitScriptWithOptions(InitScriptOptions{}) catch {
            threw = true;
        };
        checkCase(&passed, &failed, "should throw without path and content", threw);
    }

    // 5. should work with trailing comments
    if (shouldRunCase(case_filter, "should work with trailing comments")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("// comment") catch {};
        page.addInitScript("window.secret = 42;") catch {};
        * = page.goto("data:text/html,<html></html>", GotoOptions{}) catch {};
        const ok = evalContains(page, "secret", "42");
        checkCase(&passed, &failed, "should work with trailing comments", ok);
    }

    // 6. should support multiple scripts
    if (shouldRunCase(case_filter, "should support multiple scripts")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window['script1'] = 1;") catch {};
        page.addInitScript("window['script2'] = 2;") catch {};
        * = page.goto(tamper_url, GotoOptions{}) catch {};
        const ok1 = evalContains(page, "window['script1']", "1");
        const ok2 = evalContains(page, "window['script2']", "2");
        checkCase(&passed, &failed, "should support multiple scripts", ok1 && ok2);
    }

    // 7. should work with CSP
    if (shouldRunCase(case_filter, "should work with CSP")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window['injected'] = 123;") catch {};
        * = page.goto(csp_url, GotoOptions{}) catch {};
        const ok_inj = evalContains(page, "window['injected']", "123");
        * = page.addScriptTag(ScriptTagOptions{ content: "window.e = 10;" }) catch "";
        const ok_csp = !evalContains(page, "window['e']", "10");
        checkCase(&passed, &failed, "should work with CSP", ok_inj && ok_csp);
    }

    // 8. should work after a cross origin navigation
    if (shouldRunCase(case_filter, "should work after a cross origin navigation")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        * = page.goto(empty_url, GotoOptions{}) catch {};
        page.addInitScript("window['injected'] = 123;") catch {};
        * = page.goto(tamper_url, GotoOptions{}) catch {};
        const ok = evalContains(page, "window['result']", "123");
        checkCase(&passed, &failed, "should work after a cross origin navigation", ok);
    }

    // 9. should remove init script after dispose
    if (shouldRunCase(case_filter, "should remove init script after dispose")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let ok = false;
        if (disp_opt := (page.addInitScriptDisposable("window['injected'] = 123;") catch null)) {
            let disp = disp_opt;
            * = page.goto(tamper_url, GotoOptions{}) catch {};
            const before = evalContains(page, "window['result']", "123");
            disp.dispose() catch {};
            * = page.goto(tamper_url, GotoOptions{}) catch {};
            const after = !evalContains(page, "window['result']", "123");
            ok = before && after;
        }
        checkCase(&passed, &failed, "should remove init script after dispose", ok);
    }

    // 10. should remove one of multiple init scripts after dispose
    if (shouldRunCase(case_filter, "should remove one of multiple init scripts after dispose")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        let ok = false;
        if (d1_opt := (page.addInitScriptDisposable("window['script1'] = 1;") catch null)) {
            let d1 = d1_opt;
            if (d2_opt := (page.addInitScriptDisposable("window['script2'] = 2;") catch null)) {
                let d2 = d2_opt;
                defer d2.dispose() catch {};
                * = page.goto(tamper_url, GotoOptions{}) catch {};
                const b1 = evalContains(page, "window['script1']", "1");
                const b2 = evalContains(page, "window['script2']", "2");
                d1.dispose() catch {};
                * = page.goto(tamper_url, GotoOptions{}) catch {};
                const a1 = !evalContains(page, "window['script1']", "1");
                const a2 = evalContains(page, "window['script2']", "2");
                ok = b1 && b2 && a1 && a2;
            }
        }
        checkCase(&passed, &failed, "should remove one of multiple init scripts after dispose", ok);
    }

    // 11. init script should run only once in iframe
    if (shouldRunCase(case_filter, "init script should run only once in iframe")) {
        const page: *Page = browser.newPage() catch return SuiteResult{};
        defer page.close();
        page.addInitScript("window.__initCount = (window.__initCount || 0) + 1;") catch {};
        * = page.goto(frame_url, GotoOptions{}) catch {};
        const ok = evalContains(page, "window.__initCount === 1", "true");
        checkCase(&passed, &failed, "init script should run only once in iframe", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
