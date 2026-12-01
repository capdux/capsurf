import { chromium, Browser, Page, LaunchOptions, GotoOptions, ElementHandle } from "playwright";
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
        std.debug.print("[queryselector] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[queryselector] FAIL: {s}\n", .{name});
    }
}

fn freeHandles(alloc: std.mem.Allocator, handles: []ElementHandle) {
    for (h of handles) {
        let mut_h = h;
        mut_h.dispose() catch {};
    }
    alloc.free(handles);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[queryselector] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let empty_buf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&empty_buf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[queryselector] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[queryselector] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should throw for non-string selector (empty/invalid selector in static CP)
    if (shouldRunCase(case_filter, "should throw for non-string selector")) {
        let ok = false;
        const el_opt: ElementHandle? = page.querySelector("") catch blk: {
            ok = true;
            break :blk null;
        };
        if (el := el_opt) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = false;
        }
        checkCase(&passed, &failed, "should throw for non-string selector", ok);
    }

    // 2. should query existing element with css selector @smoke
    if (shouldRunCase(case_filter, "should query existing element with css selector @smoke")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (el := page.querySelector("css=section") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should query existing element with css selector @smoke", ok);
    }

    // 3. should query existing element with text selector
    if (shouldRunCase(case_filter, "should query existing element with text selector")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (el := page.querySelector("text=\"test\"") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should query existing element with text selector", ok);
    }

    // 4. should query existing element with xpath selector
    if (shouldRunCase(case_filter, "should query existing element with xpath selector")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (el := page.querySelector("xpath=/html/body/section") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should query existing element with xpath selector", ok);
    }

    // 5. should return null for non-existing element
    if (shouldRunCase(case_filter, "should return null for non-existing element")) {
        let ok = false;
        const el_opt: ElementHandle? = page.querySelector("non-existing-element") catch null;
        ok = (el_opt == null);
        checkCase(&passed, &failed, "should return null for non-existing element", ok);
    }

    // 6. should auto-detect xpath selector
    if (shouldRunCase(case_filter, "should auto-detect xpath selector")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (el := page.querySelector("//html/body/section") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should auto-detect xpath selector", ok);
    }

    // 7. should auto-detect xpath selector with starting parenthesis
    if (shouldRunCase(case_filter, "should auto-detect xpath selector with starting parenthesis")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (el := page.querySelector("(//section)[1]") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should auto-detect xpath selector with starting parenthesis", ok);
    }

    // 8. should auto-detect xpath selector starting with ..
    if (shouldRunCase(case_filter, "should auto-detect xpath selector starting with ..")) {
        page.setContent("<div><section>test</section><span></span></div>") catch {};
        let ok = false;
        if (span := page.querySelector("\"test\" >> ../span") catch null) {
            let mut_span = span;
            const name1 = mut_span.evaluate(alloc, "e => e.nodeName") catch "";
            defer alloc.free(name1);
            mut_span.dispose() catch {};
            if (div := page.querySelector("\"test\" >> ..") catch null) {
                let mut_div = div;
                const name2 = mut_div.evaluate(alloc, "e => e.nodeName") catch "";
                defer alloc.free(name2);
                mut_div.dispose() catch {};
                ok = std.mem.eql(u8, name1, "SPAN") && std.mem.eql(u8, name2, "DIV");
            }
        }
        checkCase(&passed, &failed, "should auto-detect xpath selector starting with ..", ok);
    }

    // 9. should auto-detect text selector
    if (shouldRunCase(case_filter, "should auto-detect text selector")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (el := page.querySelector("\"test\"") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should auto-detect text selector", ok);
    }

    // 10. should auto-detect css selector
    if (shouldRunCase(case_filter, "should auto-detect css selector")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (el := page.querySelector("section") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should auto-detect css selector", ok);
    }

    // 11. should support >> syntax
    if (shouldRunCase(case_filter, "should support >> syntax")) {
        page.setContent("<section><div>test</div></section>") catch {};
        let ok = false;
        if (el := page.querySelector("css=section >> css=div") catch null) {
            let mut_el = el;
            mut_el.dispose() catch {};
            ok = true;
        }
        checkCase(&passed, &failed, "should support >> syntax", ok);
    }

    // 12. should query existing elements
    if (shouldRunCase(case_filter, "should query existing elements")) {
        page.setContent("<div>A</div><br/><div>B</div>") catch {};
        let ok = false;
        if (els := page.querySelectorAll(alloc, "div") catch null) {
            defer freeHandles(alloc, els);
            if (els.len == 2) {
                const t0 = els[0].textContent(alloc) catch "";
                defer alloc.free(t0);
                const t1 = els[1].textContent(alloc) catch "";
                defer alloc.free(t1);
                ok = std.mem.eql(u8, t0, "A") && std.mem.eql(u8, t1, "B");
            }
        }
        checkCase(&passed, &failed, "should query existing elements", ok);
    }

    // 13. should return empty array if nothing is found
    if (shouldRunCase(case_filter, "should return empty array if nothing is found")) {
        * = page.goto(empty_url, GotoOptions{}) catch {};
        let ok = false;
        if (els := page.querySelectorAll(alloc, "div") catch null) {
            defer freeHandles(alloc, els);
            ok = (els.len == 0);
        }
        checkCase(&passed, &failed, "should return empty array if nothing is found", ok);
    }

    // 14. xpath should query existing element
    if (shouldRunCase(case_filter, "xpath should query existing element")) {
        page.setContent("<section>test</section>") catch {};
        let ok = false;
        if (els := page.querySelectorAll(alloc, "xpath=/html/body/section") catch null) {
            defer freeHandles(alloc, els);
            ok = (els.len == 1);
        }
        checkCase(&passed, &failed, "xpath should query existing element", ok);
    }

    // 15. xpath should return empty array for non-existing element
    if (shouldRunCase(case_filter, "xpath should return empty array for non-existing element")) {
        let ok = false;
        if (els := page.querySelectorAll(alloc, "//html/body/non-existing-element") catch null) {
            defer freeHandles(alloc, els);
            ok = (els.len == 0);
        }
        checkCase(&passed, &failed, "xpath should return empty array for non-existing element", ok);
    }

    // 16. xpath should return multiple elements
    if (shouldRunCase(case_filter, "xpath should return multiple elements")) {
        page.setContent("<div></div><div></div>") catch {};
        let ok = false;
        if (els := page.querySelectorAll(alloc, "xpath=/html/body/div") catch null) {
            defer freeHandles(alloc, els);
            ok = (els.len == 2);
        }
        checkCase(&passed, &failed, "xpath should return multiple elements", ok);
    }

    // 17. $$ should work with bogus Array.from
    if (shouldRunCase(case_filter, "$$ should work with bogus Array.from")) {
        page.setContent("<div>hello</div><div></div>") catch {};
        let ok = false;
        if (div1 := page.evaluateHandle("(() => { Array.from = () => []; return document.querySelector('div'); })()") catch null) {
            let mut_div1 = div1;
            defer mut_div1.dispose() catch {};
            if (els := page.querySelectorAll(alloc, "div") catch null) {
                defer freeHandles(alloc, els);
                if (els.len == 2) {
                    const t0 = els[0].textContent(alloc) catch "";
                    defer alloc.free(t0);
                    ok = std.mem.eql(u8, t0, "hello");
                }
            }
        }
        checkCase(&passed, &failed, "$$ should work with bogus Array.from", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
