import { chromium, Browser, Page, LaunchOptions, GotoOptions } from "playwright";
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
        std.debug.print("[elementhandle_convenience] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[elementhandle_convenience] FAIL: {s}\n", .{name});
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    const http_port: u16 = port + 5;
    let srv = MiniHttpServer.init(http_port);
    if (!srv.start()) {
        std.debug.print("[elementhandle_convenience] MiniHttpServer failed on port {d}\n", .{http_port});
        return SuiteResult{};
    }
    defer srv.stop();

    let dom_buf: [128]u8 = undefined;
    const dom_url = std.fmt.bufPrint(&dom_buf, "http://127.0.0.1:{d}/dom.html", .{http_port}) catch return SuiteResult{};

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[elementhandle_convenience] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[elementhandle_convenience] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should have a nice preview
    if (shouldRunCase(case_filter, "should have a nice preview")) {
        let ok = false;
        if (_ := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector("#outer") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                if (s := (el.toString(alloc) catch null)) {
                    defer alloc.free(s);
                    ok = std.mem.eql(u8, s, "JSHandle@<div id=\"outer\" name=\"value\">…</div>");
                }
            }
        }
        checkCase(&passed, &failed, "should have a nice preview", ok);
    }

    // 2. getAttribute should work
    if (shouldRunCase(case_filter, "getAttribute should work")) {
        let ok = false;
        if (_ := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector("#outer") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                let a1_ok = false;
                let a2_ok = false;
                let a3_ok = false;
                let a4_ok = false;
                if (v1 := (el.getAttribute(alloc, "name") catch null)) {
                    defer alloc.free(v1);
                    a1_ok = std.mem.eql(u8, v1, "value");
                }
                const v2 = el.getAttribute(alloc, "foo") catch null;
                if (v2 == null) a2_ok = true else alloc.free(v2.?);

                if (v3 := (page.getAttribute(alloc, "#outer", "name") catch null)) {
                    defer alloc.free(v3);
                    a3_ok = std.mem.eql(u8, v3, "value");
                }
                const v4 = page.getAttribute(alloc, "#outer", "foo") catch null;
                if (v4 == null) a4_ok = true else alloc.free(v4.?);

                ok = a1_ok && a2_ok && a3_ok && a4_ok;
            }
        }
        checkCase(*passed, *failed, "getAttribute should work", ok);
    }

    // 3. inputValue should work
    if (shouldRunCase(case_filter, "inputValue should work")) {
        let ok = false;
        if (_ := (page.goto(dom_url, GotoOptions{}) catch null)) {
            page.selectOption("#select", "foo") catch {};
            page.fill("#textarea", "text value") catch {};
            page.fill("#input", "input value") catch {};
            let s_ok = false;
            let t_ok = false;
            let i_ok = false;
            if (sel_opt := (page.querySelector("#select") catch null)) {
                let el = sel_opt;
                defer el.dispose() catch {};
                if (v := (el.inputValue(alloc) catch null)) {
                    defer alloc.free(v);
                    s_ok = std.mem.eql(u8, v, "foo");
                }
            }
            if (ta_opt := (page.querySelector("#textarea") catch null)) {
                let el = ta_opt;
                defer el.dispose() catch {};
                if (v := (el.inputValue(alloc) catch null)) {
                    defer alloc.free(v);
                    t_ok = std.mem.eql(u8, v, "text value");
                }
            }
            if (inp_opt := (page.querySelector("#input") catch null)) {
                let el = inp_opt;
                defer el.dispose() catch {};
                if (v := (el.inputValue(alloc) catch null)) {
                    defer alloc.free(v);
                    i_ok = std.mem.eql(u8, v, "input value");
                }
            }
            ok = s_ok && t_ok && i_ok;
        }
        checkCase(*passed, *failed, "inputValue should work", ok);
    }

    // 4. innerHTML should work
    if (shouldRunCase(case_filter, "innerHTML should work")) {
        let ok = false;
        if (_ := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector("#outer") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                let h1_ok = false;
                let h2_ok = false;
                if (s1 := (el.innerHTML(alloc) catch null)) {
                    defer alloc.free(s1);
                    h1_ok = std.mem.eql(u8, s1, "<div id=\"inner\">Text,\nmore text</div>");
                }
                if (s2 := (page.innerHTML(alloc, "#outer") catch null)) {
                    defer alloc.free(s2);
                    h2_ok = std.mem.eql(u8, s2, "<div id=\"inner\">Text,\nmore text</div>");
                }
                ok = h1_ok && h2_ok;
            }
        }
        checkCase(*passed, *failed, "innerHTML should work", ok);
    }

    // 5. innerText should work
    if (shouldRunCase(case_filter, "innerText should work")) {
        let ok = false;
        if (_ := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector("#inner") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                let t1_ok = false;
                let t2_ok = false;
                if (s1 := (el.innerText(alloc) catch null)) {
                    defer alloc.free(s1);
                    t1_ok = std.mem.eql(u8, s1, "Text, more text");
                }
                if (s2 := (page.innerText(alloc, "#inner") catch null)) {
                    defer alloc.free(s2);
                    t2_ok = std.mem.eql(u8, s2, "Text, more text");
                }
                ok = t1_ok && t2_ok;
            }
        }
        checkCase(*passed, *failed, "innerText should work", ok);
    }

    // 6. innerText should throw
    if (shouldRunCase(case_filter, "innerText should throw")) {
        let ok = false;
        page.setContent("<svg>text</svg>") catch {};
        let threw1 = false;
        if (s1 := (page.innerText(alloc, "svg") catch null)) {
            alloc.free(s1);
        } else {
            threw1 = true;
        }
        let threw2 = false;
        if (el_opt := (page.querySelector("svg") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            if (s2 := (el.innerText(alloc) catch null)) {
                alloc.free(s2);
            } else {
                threw2 = true;
            }
        }
        ok = threw1 && threw2;
        checkCase(*passed, *failed, "innerText should throw", ok);
    }

    // 7. textContent should work
    if (shouldRunCase(case_filter, "textContent should work")) {
        let ok = false;
        if (_ := (page.goto(dom_url, GotoOptions{}) catch null)) {
            if (el_opt := (page.querySelector("#inner") catch null)) {
                let el = el_opt;
                defer el.dispose() catch {};
                let t1_ok = false;
                let t2_ok = false;
                if (s1 := (el.textContent(alloc) catch null)) {
                    defer alloc.free(s1);
                    t1_ok = std.mem.eql(u8, s1, "Text,\nmore text");
                }
                if (s2 := (page.textContent(alloc, "#inner") catch null)) {
                    defer alloc.free(s2);
                    t2_ok = std.mem.eql(u8, s2, "Text,\nmore text");
                }
                ok = t1_ok && t2_ok;
            }
        }
        checkCase(*passed, *failed, "textContent should work", ok);
    }

    // 8. textContent should work on ShadowRoot
    if (shouldRunCase(case_filter, "textContent should work on ShadowRoot")) {
        let ok = false;
        page.setContent(
            "<div></div><script>document.querySelector('div').attachShadow({ mode: 'open' }).innerHTML = '<div>hello</div>';</script>",
        ) catch {};
        if (div_opt := (page.querySelector("div") catch null)) {
            let div = div_opt;
            defer div.dispose() catch {};
            if (root_h_opt := (div.evaluateHandle("div => div.shadowRoot") catch null)) {
                let root_h = root_h_opt;
                defer root_h.dispose() catch {};
                if (root_el_opt := root_h.asElement()) {
                    let root_el = root_el_opt;
                    defer root_el.dispose() catch {};
                    if (tc := (root_el.textContent(alloc) catch null)) {
                        defer alloc.free(tc);
                        ok = std.mem.eql(u8, tc, "hello");
                    }
                }
            }
        }
        checkCase(*passed, *failed, "textContent should work on ShadowRoot", ok);
    }

    // 9. isVisible and isHidden should work
    if (shouldRunCase(case_filter, "isVisible and isHidden should work")) {
        let ok = false;
        page.setContent("<div>Hi</div><span></span>") catch {};
        let div_ok = false;
        let span_ok = false;
        if (div_opt := (page.querySelector("div") catch null)) {
            let div = div_opt;
            defer div.dispose() catch {};
            const vis = div.isVisible() catch false;
            const hid = div.isHidden() catch true;
            div_ok = vis && !hid;
        }
        if (span_opt := (page.querySelector("span") catch null)) {
            let span = span_opt;
            defer span.dispose() catch {};
            const vis = span.isVisible() catch true;
            const hid = span.isHidden() catch false;
            span_ok = !vis && hid;
        }
        ok = div_ok && span_ok;
        checkCase(*passed, *failed, "isVisible and isHidden should work", ok);
    }

    // 10. isVisible should not throw when the DOM element is not connected
    if (shouldRunCase(case_filter, "isVisible should not throw when the DOM element is not connected")) {
        let ok = true;
        page.setContent("<div id=\"root\"></div>") catch {};
        * = page.evaluate(
            "(() => { function insert() { const r = document.getElementById('root'); if (r) r.innerHTML = '<div id=\"problem\">Problem</div>'; window.requestAnimationFrame(remove); } " ++
            "function remove() { const n = document.getElementById('problem'); if (n && n.parentNode) n.parentNode.removeChild(n); window.requestAnimationFrame(insert); } " ++
            "window.requestAnimationFrame(insert); })()",
        ) catch "";
        let i: u32 = 0;
        while (i < 10) : (i += 1) {
            * = page.isVisible("#problem") catch {
                ok = false;
                break;
            };
        }
        checkCase(*passed, *failed, "isVisible should not throw when the DOM element is not connected", ok);
    }

    // 11. isEnabled and isDisabled should work
    if (shouldRunCase(case_filter, "isEnabled and isDisabled should work")) {
        let ok = false;
        page.setContent("<button id='b1'>enabled</button><button id='b2' disabled>disabled</button>") catch {};
        let b1_ok = false;
        let b2_ok = false;
        if (b1_opt := (page.querySelector("#b1") catch null)) {
            let b1 = b1_opt;
            defer b1.dispose() catch {};
            const en = b1.isEnabled() catch false;
            const dis = b1.isDisabled() catch true;
            b1_ok = en && !dis;
        }
        if (b2_opt := (page.querySelector("#b2") catch null)) {
            let b2 = b2_opt;
            defer b2.dispose() catch {};
            const en = b2.isEnabled() catch true;
            const dis = b2.isDisabled() catch false;
            b2_ok = !en && dis;
        }
        ok = b1_ok && b2_ok;
        checkCase(*passed, *failed, "isEnabled and isDisabled should work", ok);
    }

    // 12. isEnabled and isDisabled should work with <select/> option/optgroup correctly
    if (shouldRunCase(case_filter, "isEnabled and isDisabled should work with <select/> option/optgroup correctly")) {
        let ok = false;
        page.setContent("<select><option id='o1' disabled>1</option><option id='o2'>2</option></select>") catch {};
        let o1_ok = false;
        let o2_ok = false;
        if (o1_opt := (page.querySelector("#o1") catch null)) {
            let o1 = o1_opt;
            defer o1.dispose() catch {};
            o1_ok = o1.isDisabled() catch false;
        }
        if (o2_opt := (page.querySelector("#o2") catch null)) {
            let o2 = o2_opt;
            defer o2.dispose() catch {};
            const en = o2.isEnabled() catch false;
            const dis = o2.isDisabled() catch true;
            o2_ok = en && !dis;
        }
        ok = o1_ok && o2_ok;
        checkCase(*passed, *failed, "isEnabled and isDisabled should work with <select/> option/optgroup correctly", ok);
    }

    // 13. isEditable should work
    if (shouldRunCase(case_filter, "isEditable should work")) {
        let ok = false;
        page.setContent("<input id='i1'><input id='i2' readonly><input id='i3' disabled><textarea id='t1'></textarea><div id='d1'></div>") catch {};
        let i1_ok = false;
        let i2_ok = false;
        let i3_ok = false;
        let t1_ok = false;
        let d1_ok = false;
        if (el_opt := (page.querySelector("#i1") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            i1_ok = el.isEditable() catch false;
        }
        if (el_opt := (page.querySelector("#i2") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            i2_ok = !(el.isEditable() catch true);
        }
        if (el_opt := (page.querySelector("#i3") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            i3_ok = !(el.isEditable() catch true);
        }
        if (el_opt := (page.querySelector("#t1") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            t1_ok = el.isEditable() catch false;
        }
        if (el_opt := (page.querySelector("#d1") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            d1_ok = !(el.isEditable() catch true);
        }
        ok = i1_ok && i2_ok && i3_ok && t1_ok && d1_ok;
        checkCase(*passed, *failed, "isEditable should work", ok);
    }

    // 14. isChecked should work
    if (shouldRunCase(case_filter, "isChecked should work")) {
        let ok = false;
        page.setContent("<input type='checkbox' checked><div>Not a checkbox</div>") catch {};
        if (el_opt := (page.querySelector("input") catch null)) {
            let el = el_opt;
            defer el.dispose() catch {};
            const c1 = el.isChecked() catch false;
            const c2 = page.isChecked("input") catch false;
            if (ev := (el.evaluate(alloc, "input => input.checked = false") catch null)) {
                alloc.free(ev);
            }
            const c3 = el.isChecked() catch true;
            const c4 = page.isChecked("input") catch true;
            let threw = false;
            * = page.isChecked("div") catch {
                threw = true;
            };
            ok = c1 && c2 && (!c3) && (!c4) && threw;
        }
        checkCase(*passed, *failed, "isChecked should work", ok);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
