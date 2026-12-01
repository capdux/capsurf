import { chromium, Browser, Page, LaunchOptions, GotoOptions, ScriptTagOptions } from "playwright";
import { MiniHttpServer } from "./mini_http";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn evalContains(res: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, res, "exceptionDetails") == null && std.mem.indexOf(u8, res, needle) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_add_script_tag] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_add_script_tag] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let srv = MiniHttpServer.init(20499);
    if (!srv.start()) {
        std.debug.print("[page_add_script_tag] http server failed to start\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_add_script_tag] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_add_script_tag] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    const empty_url = "http://127.0.0.1:20499/empty.html";
    const csp_url = "http://127.0.0.1:20499/csp.html";
    const cross_js_url = "http://localhost:20499/injectedfile.js";

    // 1. should throw an error if no options are provided
    if (shouldRunCase(case_filter, "should throw an error if no options are provided")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let got_err = false;
        * = page.addScriptTag(ScriptTagOptions{}) catch {
            got_err = true;
        };
        checkCase(&passed, &failed, "should throw an error if no options are provided", got_err);
    }

    // 2. should work with a url
    if (shouldRunCase(case_filter, "should work with a url")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const tag = page.addScriptTag(ScriptTagOptions{ url: "/injectedfile.js" }) catch "";
        const val = page.evaluate("window.__injected") catch "";
        checkCase(&passed, &failed, "should work with a url", tag.len > 0 && evalContains(val, ":42"));
    }

    // 3. should work with a url and type=module
    if (shouldRunCase(case_filter, "should work with a url and type=module")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.addScriptTag(ScriptTagOptions{ url: "/es6/es6import.js", tag_type: "module" }) catch "";
        * = page.waitForFunction("window.__es6injected !== undefined", 2000) catch "";
        const val = page.evaluate("window.__es6injected") catch "";
        checkCase(&passed, &failed, "should work with a url and type=module", evalContains(val, ":42"));
    }

    // 4. should work with a content and type=module
    if (shouldRunCase(case_filter, "should work with a content and type=module")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        * = page.addScriptTag(ScriptTagOptions{
            content: "import num from \"/es6/es6module.js\"; window.__es6injected = num;",
            tag_type: "module",
        }) catch "";
        * = page.waitForFunction("window.__es6injected !== undefined", 2000) catch "";
        const val = page.evaluate("window.__es6injected") catch "";
        checkCase(&passed, &failed, "should work with a content and type=module", evalContains(val, ":42"));
    }

    // 5. should throw an error if loading from url fail
    if (shouldRunCase(case_filter, "should throw an error if loading from url fail")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let got_err = false;
        * = page.addScriptTag(ScriptTagOptions{ url: "/nonexistfile.js" }) catch {
            got_err = true;
        };
        checkCase(&passed, &failed, "should throw an error if loading from url fail", got_err);
    }

    // 6. should work with a path
    if (shouldRunCase(case_filter, "should work with a path")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const tag = page.addScriptTag(ScriptTagOptions{
            path: "/data/dev/capsurf/test/pw/.playwright/tests/assets/injectedfile.js",
        }) catch "";
        const val = page.evaluate("window.__injected") catch "";
        checkCase(&passed, &failed, "should work with a path", tag.len > 0 && evalContains(val, ":42"));
    }

    // 7. should work with content
    if (shouldRunCase(case_filter, "should work with content")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        const tag = page.addScriptTag(ScriptTagOptions{ content: "window[\"__injected\"] = 35;" }) catch "";
        const val = page.evaluate("window.__injected") catch "";
        checkCase(&passed, &failed, "should work with content", tag.len > 0 && evalContains(val, ":35"));
    }

    // 8. should throw when added with content to the CSP page
    if (shouldRunCase(case_filter, "should throw when added with content to the CSP page")) {
        * = page.goto(csp_url, GotoOptions{}) catch {};
        let got_err = false;
        * = page.addScriptTag(ScriptTagOptions{ content: "window[\"__injected\"] = 35;" }) catch {
            got_err = true;
        };
        checkCase(&passed, &failed, "should throw when added with content to the CSP page", got_err);
    }

    // 9. should throw when added with URL to the CSP page
    if (shouldRunCase(case_filter, "should throw when added with URL to the CSP page")) {
        * = page.goto(csp_url, GotoOptions{}) catch {};
        let got_err = false;
        * = page.addScriptTag(ScriptTagOptions{ url: cross_js_url }) catch {
            got_err = true;
        };
        checkCase(&passed, &failed, "should throw when added with URL to the CSP page", got_err);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}
