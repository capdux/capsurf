import { chromium, Browser, Page, LaunchOptions, GotoOptions, ElementHandle, JSHandle } from "playwright";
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

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[elementhandle_query_selector] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_query_selector] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const http_port: u16 = port + 1000;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[elementhandle_query_selector] failed to start MiniHttpServer on {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let url_buf: [256]u8 = undefined;
    const playground_url = std.fmt.bufPrint(&url_buf, "http://127.0.0.1:{d}/playground.html", .{http_port}) catch return SuiteResult{};
    let empty_buf: [256]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[elementhandle_query_selector] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_query_selector] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should query existing element
    if (shouldRunCase(case_filter, "should query existing element")) {
        * = page.goto(playground_url, GotoOptions{}) catch null;
        page.setContent("<html><body><div class=\"second\"><div class=\"inner\">A</div></div></body></html>") catch {};
        let ok = false;
        if (html_opt := page.querySelector("html") catch null) {
            if (sec_opt := html_opt.querySelector(".second") catch null) {
                if (inn_opt := sec_opt.querySelector(".inner") catch null) {
                    const content = inn_opt.textContent(alloc) catch "";
                    ok = std.mem.eql(u8, content, "A");
                }
            }
        }
        checkCase(&passed, &failed, "should query existing element", ok);
    }

    // 2. should return null for non-existing element
    if (shouldRunCase(case_filter, "should return null for non-existing element")) {
        page.setContent("<html><body><div class=\"second\"><div class=\"inner\">B</div></div></body></html>") catch {};
        let ok = false;
        if (html_opt := page.querySelector("html") catch null) {
            const sec_opt = html_opt.querySelector(".third") catch null;
            ok = (sec_opt == null);
        }
        checkCase(&passed, &failed, "should return null for non-existing element", ok);
    }

    // 3. should work for adopted elements
    if (shouldRunCase(case_filter, "should work for adopted elements")) {
        * = page.goto(empty_url, GotoOptions{}) catch null;
        let ok = false;
        let open_buf: [512]u8 = undefined;
        const open_js = std.fmt.bufPrint(&open_buf, "window['__popup'] = window.open('{s}')", .{empty_url}) catch "";
        * = page.evaluate(open_js) catch "";
        * = page.waitForEvent("popup", 1500) catch "";

        if (div_js := page.evaluateHandle("(() => { const div = document.createElement('div'); document.body.appendChild(div); const span = document.createElement('span'); span.textContent = 'hello'; div.appendChild(span); return div; })()") catch null) {
            if (div_h := div_js.asElement()) {
                let before_ok = false;
                if (sp1 := div_h.querySelector("span") catch null) {
                    const t1 = sp1.textContent(alloc) catch "";
                    before_ok = std.mem.eql(u8, t1, "hello");
                }
                * = page.evaluate("(() => { const div = document.querySelector('div'); if (window['__popup'] && window['__popup'].document) window['__popup'].document.body.appendChild(div); })()") catch "";
                let after_ok = false;
                if (sp2 := div_h.querySelector("span") catch null) {
                    const t2 = sp2.textContent(alloc) catch "";
                    after_ok = std.mem.eql(u8, t2, "hello");
                }
                ok = before_ok && after_ok;
            }
        }
        checkCase(&passed, &failed, "should work for adopted elements", ok);
    }

    // 4. should query existing elements
    if (shouldRunCase(case_filter, "should query existing elements")) {
        page.setContent("<html><body><div>A</div><br/><div>B</div></body></html>") catch {};
        let ok = false;
        if (html_opt := page.querySelector("html") catch null) {
            const elems = html_opt.querySelectorAll(alloc, "div") catch &.{};
            if (elems.len == 2) {
                const t0 = elems[0].textContent(alloc) catch "";
                const t1 = elems[1].textContent(alloc) catch "";
                ok = std.mem.eql(u8, t0, "A") && std.mem.eql(u8, t1, "B");
            }
        }
        checkCase(&passed, &failed, "should query existing elements", ok);
    }

    // 5. should return empty array for non-existing elements
    if (shouldRunCase(case_filter, "should return empty array for non-existing elements")) {
        page.setContent("<html><body><span>A</span><br/><span>B</span></body></html>") catch {};
        let ok = false;
        if (html_opt := page.querySelector("html") catch null) {
            const elems = html_opt.querySelectorAll(alloc, "div") catch &.{};
            ok = (elems.len == 0);
        }
        checkCase(&passed, &failed, "should return empty array for non-existing elements", ok);
    }

    // 6. xpath should query existing element
    if (shouldRunCase(case_filter, "xpath should query existing element")) {
        * = page.goto(playground_url, GotoOptions{}) catch null;
        page.setContent("<html><body><div class=\"second\"><div class=\"inner\">A</div></div></body></html>") catch {};
        let ok = false;
        if (html_opt := page.querySelector("html") catch null) {
            const second = html_opt.querySelectorAll(alloc, "xpath=./body/div[contains(@class, 'second')]") catch &.{};
            if (second.len > 0) {
                const inner = second[0].querySelectorAll(alloc, "xpath=./div[contains(@class, 'inner')]") catch &.{};
                if (inner.len > 0) {
                    const content = inner[0].textContent(alloc) catch "";
                    ok = std.mem.eql(u8, content, "A");
                }
            }
        }
        checkCase(&passed, &failed, "xpath should query existing element", ok);
    }

    // 7. xpath should return null for non-existing element
    if (shouldRunCase(case_filter, "xpath should return null for non-existing element")) {
        page.setContent("<html><body><div class=\"second\"><div class=\"inner\">B</div></div></body></html>") catch {};
        let ok = false;
        if (html_opt := page.querySelector("html") catch null) {
            const second = html_opt.querySelectorAll(alloc, "xpath=/div[contains(@class, 'third')]") catch null;
            if (s := second) {
                ok = (s.len == 0);
            }
        }
        checkCase(&passed, &failed, "xpath should return null for non-existing element", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}
