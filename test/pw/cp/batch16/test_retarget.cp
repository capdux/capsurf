import { chromium, Browser, Page, LaunchOptions, Locator, ElementHandle } from "playwright";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn extractCdpValue(raw: []const u8): []const u8 {
    const key = "\"value\":";
    const idx = std.mem.indexOf(u8, raw, key) orelse return "";
    const rest = std.mem.trimStart(u8, raw[idx + key.len ..], " \t");
    if (rest.len == 0) return "";
    if (rest[0] == '"') {
        const end_q = std.mem.indexOfScalarPos(u8, rest, 1, '"') orelse return "";
        return rest[1..end_q];
    }
    let end: usize = 0;
    while (end < rest.len && rest[end] != ',' && rest[end] != '}' && rest[end] != ' ' && rest[end] != '\n') : (end += 1) {}
    return rest[0..end];
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[retarget] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[retarget] FAIL: {s}\n", .{name});
    }
}

struct RetargetCase {
    dom: []const u8,
    locator: []const u8,
    expected: bool,
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    let arena = std.heap.ArenaAllocator.init(gpa.allocator());
    defer arena.deinit();
    const alloc: std.mem.Allocator = arena.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[retarget] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[retarget] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. element state checks should work as expected for label with zero-sized input
    if (shouldRunCase(case_filter, "element state checks zero-sized input")) {
        page.setContent(
            "<label>Click me<input disabled style=\"width:0;height:0;padding:0;margin:0;border:0;\"></label>",
        ) catch {};
        const vis = page.isVisible("text=Click me") catch false;
        const hid = page.isHidden("text=Click me") catch true;
        const ena = page.isEnabled("text=Click me") catch true;
        const dis = page.isDisabled("text=Click me") catch false;
        checkCase(&passed, &failed, "element state checks zero-sized input", vis && !hid && !ena && dis);
    }

    // 2. should check the box outside shadow dom label
    if (shouldRunCase(case_filter, "should check the box outside shadow dom label")) {
        page.setContent("<div></div>") catch {};
        * = page.evaluate(
            "(() => { const div = document.querySelector('div'); const root = div.attachShadow({ mode: 'open' }); const label = document.createElement('label'); label.setAttribute('for', 'target'); label.textContent = 'Click me'; root.appendChild(label); const input = document.createElement('input'); input.setAttribute('type', 'checkbox'); input.setAttribute('id', 'target'); root.appendChild(input); })()",
        ) catch "";
        page.check("label") catch {};
        const checked = page.evaluate("document.querySelector('input') ? document.querySelector('input').checked : false") catch "";
        checkCase(&passed, &failed, "should check the box outside shadow dom label", std.mem.eql(u8, extractCdpValue(checked), "true"));
    }

    // 3. enabled/disabled retargeting
    if (shouldRunCase(case_filter, "enabled/disabled retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<label><input id=target></label>", locator: "label", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><input id=target>", locator: "label", expected: true },
            RetargetCase{ dom: "<input id=target>", locator: "input", expected: true },
            RetargetCase{ dom: "<button>Button <input id=target></button>", locator: "input", expected: true },
            RetargetCase{ dom: "<button disabled>Button <input id=target></button>", locator: "input", expected: true },
            RetargetCase{ dom: "<label><li role=menuitem id=target aria-disabled=false></li></label>", locator: "li", expected: true },
            RetargetCase{ dom: "<label><input id=target disabled></label>", locator: "label", expected: false },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><input id=target disabled>", locator: "label", expected: false },
            RetargetCase{ dom: "<input id=target disabled>", locator: "input", expected: false },
            RetargetCase{ dom: "<button>Button <input id=target disabled></button>", locator: "input", expected: false },
            RetargetCase{ dom: "<button disabled>Button <input id=target disabled></button>", locator: "input", expected: false },
            RetargetCase{ dom: "<label><li role=menuitem id=target aria-disabled=true></li></label>", locator: "li", expected: false },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const ena = target.isEnabled() catch !c.expected;
            const dis = target.isDisabled() catch c.expected;
            if (ena != c.expected || dis != !c.expected) {
                all_ok = false;
            }
            if (h := page.querySelector(c.locator) catch null) {
                const he = h.isEnabled() catch !c.expected;
                const hd = h.isDisabled() catch c.expected;
                if (he != c.expected || hd != !c.expected) {
                    all_ok = false;
                }
            } else {
                all_ok = false;
            }
        }
        checkCase(&passed, &failed, "enabled/disabled retargeting", all_ok);
    }

    // 4. visible/hidden retargeting
    if (shouldRunCase(case_filter, "visible/hidden retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<label>Text <span id=target>content</span></label>", locator: "label", expected: true },
            RetargetCase{ dom: "<label>Text <span id=target hidden>content</span></label>", locator: "label", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><span id=target>content</span>", locator: "label", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><span id=target hidden>content</span>", locator: "label", expected: true },
            RetargetCase{ dom: "<span id=target>content</span>", locator: "span", expected: true },
            RetargetCase{ dom: "<button>Button <span id=target>content</span></button>", locator: "span", expected: true },
            RetargetCase{ dom: "<label hidden>Text <span id=target>content</span></label>", locator: "label", expected: false },
            RetargetCase{ dom: "<label hidden for=\"target\"><h1>Text</h1></label><span id=target>content</span>", locator: "label", expected: false },
            RetargetCase{ dom: "<span id=target hidden>content</span>", locator: "span", expected: false },
            RetargetCase{ dom: "<button>Button <span id=target hidden>content</span></button>", locator: "span", expected: false },
            RetargetCase{ dom: "<button hidden>Button <span id=target>content</span></button>", locator: "span", expected: false },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const vis = target.isVisible() catch !c.expected;
            const hid = target.isHidden() catch c.expected;
            if (vis != c.expected || hid != !c.expected) {
                all_ok = false;
            }
            if (h := page.querySelector(c.locator) catch null) {
                const hv = h.isVisible() catch !c.expected;
                const hh = h.isHidden() catch c.expected;
                if (hv != c.expected || hh != !c.expected) {
                    all_ok = false;
                }
            } else {
                all_ok = false;
            }
        }
        checkCase(&passed, &failed, "visible/hidden retargeting", all_ok);
    }

    // 5. editable retargeting
    if (shouldRunCase(case_filter, "editable retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<label>Text <input id=target></label>", locator: "label", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><input id=target>", locator: "label", expected: true },
            RetargetCase{ dom: "<input id=target>", locator: "input", expected: true },
            RetargetCase{ dom: "<button>Button <input id=target></button>", locator: "input", expected: true },
            RetargetCase{ dom: "<button readonly>Button <input id=target></button>", locator: "input", expected: true },
            RetargetCase{ dom: "<label>Text <input id=target readonly></label>", locator: "label", expected: false },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><input id=target readonly>", locator: "label", expected: false },
            RetargetCase{ dom: "<input id=target readonly>", locator: "input", expected: false },
            RetargetCase{ dom: "<button>Button <input id=target readonly></button>", locator: "input", expected: false },
            RetargetCase{ dom: "<button readonly>Button <input id=target readonly></button>", locator: "input", expected: false },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const ed = target.isEditable() catch !c.expected;
            if (ed != c.expected) {
                all_ok = false;
            }
        }
        checkCase(&passed, &failed, "editable retargeting", all_ok);
    }

    // 6. input value retargeting
    if (shouldRunCase(case_filter, "input value retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<label>Text <input id=target></label>", locator: "label", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><input id=target>", locator: "label", expected: true },
            RetargetCase{ dom: "<input id=target>", locator: "input", expected: true },
            RetargetCase{ dom: "<button>Button <input id=target></button>", locator: "input", expected: true },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const v0 = target.inputValue(alloc) catch "err";
            if (!std.mem.eql(u8, v0, "")) all_ok = false;
            target.fill("foo") catch { all_ok = false; };
            const v1 = target.inputValue(alloc) catch "err";
            if (!std.mem.eql(u8, v1, "foo")) all_ok = false;
            * = page.evaluate("document.querySelector('#target').value = 'bar'") catch "";
            const v2 = target.inputValue(alloc) catch "err";
            if (!std.mem.eql(u8, v2, "bar")) all_ok = false;
            if (h := page.querySelector(c.locator) catch null) {
                const hv = h.inputValue(alloc) catch "err";
                if (!std.mem.eql(u8, hv, "bar")) all_ok = false;
            } else {
                all_ok = false;
            }
        }
        checkCase(&passed, &failed, "input value retargeting", all_ok);
    }

    // 7. selection retargeting (contenteditable)
    if (shouldRunCase(case_filter, "selection retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<div contenteditable id=target>content</div>", locator: "div", expected: true },
            RetargetCase{ dom: "<button>Button <div contenteditable id=target>content</div></button>", locator: "div", expected: true },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const ed = target.isEditable() catch false;
            if (!ed) all_ok = false;
            target.fill("foo") catch { all_ok = false; };
            const txt = page.locator("#target").textContent(alloc) catch "";
            if (!std.mem.eql(u8, txt, "foo")) all_ok = false;
        }
        checkCase(&passed, &failed, "selection retargeting", all_ok);
    }

    // 8. select options retargeting
    if (shouldRunCase(case_filter, "select options retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<label>Text <select id=target multiple><option value=dog selected>Dog</option><option value=cat>Cat</option></select></label>", locator: "label", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><select id=target multiple><option value=dog selected>Dog</option><option value=cat>Cat</option></select>", locator: "label", expected: true },
            RetargetCase{ dom: "<select id=target multiple><option value=dog selected>Dog</option><option value=cat>Cat</option></select>", locator: "select", expected: true },
            RetargetCase{ dom: "<button>Button <select id=target multiple><option value=dog selected>Dog</option><option value=cat>Cat</option></select></button>", locator: "select", expected: true },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const v0 = target.inputValue(alloc) catch "";
            if (!std.mem.eql(u8, v0, "dog")) all_ok = false;
            target.selectOption("cat") catch { all_ok = false; };
            const v1 = target.inputValue(alloc) catch "";
            if (!std.mem.eql(u8, v1, "cat")) all_ok = false;
        }
        checkCase(&passed, &failed, "select options retargeting", all_ok);
    }

    // 9. direct actions retargeting
    if (shouldRunCase(case_filter, "direct actions retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<label>Text <div>content</div><input id=target value=oh></label>", locator: "div", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><div>content</div><input id=target value=oh>", locator: "div", expected: true },
            RetargetCase{ dom: "<div>content</div>", locator: "div", expected: true },
            RetargetCase{ dom: "<button>Button <div>content</div></button>", locator: "div", expected: true },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const it = target.innerText(alloc) catch "";
            const tc = target.textContent(alloc) catch "";
            const cnt = target.count() catch 0;
            if (!std.mem.eql(u8, it, "content") || !std.mem.eql(u8, tc, "content") || cnt != 1) {
                all_ok = false;
            }
            * = page.evaluate("(() => { const d = document.querySelector('div'); d.id = 'myid'; d.classList.add('cls'); })()") catch "";
            const id_attr = target.getAttribute(alloc, "id") catch null;
            if (v := id_attr) {
                if (!std.mem.eql(u8, v, "myid")) all_ok = false;
            } else {
                all_ok = false;
            }
        }
        checkCase(&passed, &failed, "direct actions retargeting", all_ok);
    }

    // 10. check retargeting
    if (shouldRunCase(case_filter, "check retargeting")) {
        const cases: []const RetargetCase = [
            RetargetCase{ dom: "<label>Text <input type=checkbox id=target></label>", locator: "label", expected: true },
            RetargetCase{ dom: "<label for=\"target\"><h1>Text</h1></label><input type=checkbox id=target>", locator: "label", expected: true },
            RetargetCase{ dom: "<input type=checkbox id=target>", locator: "input", expected: true },
            RetargetCase{ dom: "<button>Button <input type=checkbox id=target></button>", locator: "input", expected: true },
        ];
        let all_ok = true;
        for (c of cases) {
            page.setContent(c.dom) catch {};
            const target: Locator = page.locator(c.locator);
            const c0 = target.isChecked() catch true;
            if (c0) all_ok = false;
            * = page.evaluate("document.querySelector('input').checked = true") catch "";
            const c1 = target.isChecked() catch false;
            if (!c1) all_ok = false;
            target.uncheck() catch { all_ok = false; };
            const c2 = page.evaluate("document.querySelector('input').checked") catch "";
            if (!std.mem.eql(u8, extractCdpValue(c2), "false")) all_ok = false;
            target.check() catch { all_ok = false; };
            const c3 = page.evaluate("document.querySelector('input').checked") catch "";
            if (!std.mem.eql(u8, extractCdpValue(c3), "true")) all_ok = false;
        }
        checkCase(&passed, &failed, "check retargeting", all_ok);
    }

    // 11. should not retarget anchor into parent label
    if (shouldRunCase(case_filter, "should not retarget anchor into parent label")) {
        page.setContent("<label disabled>Text<a href='#' onclick='window.__clicked=1'>Target</a></label>") catch {};
        page.locator("a").click() catch {};
        const v1 = page.evaluate("window.__clicked") catch "";

        page.setContent("<input type=\"radio\" id=\"input-id\" checked disabled /><label for=\"input-id\">Text<a href='#' onclick='window.__clicked=2'>Target</a></label>") catch {};
        page.locator("a").click() catch {};
        const v2 = page.evaluate("window.__clicked") catch "";
        checkCase(&passed, &failed, "should not retarget anchor into parent label", std.mem.eql(u8, extractCdpValue(v1), "1") && std.mem.eql(u8, extractCdpValue(v2), "2"));
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
