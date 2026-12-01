import { chromium, Browser, Page, LaunchOptions, Locator } from "playwright";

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
        std.debug.print("[expect_boolean] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_boolean] FAIL: {s}\n", .{name});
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

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[expect_boolean] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_boolean] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. toBeChecked: default
    if (shouldRunCase(case_filter, "toBeChecked: default")) {
        page.setContent("<input type=checkbox checked></input>") catch {};
        const loc: Locator = page.locator("input");
        const checked = loc.isChecked() catch false;
        checkCase(&passed, &failed, "toBeChecked: default", checked == true);
    }

    // 2. toBeChecked: unchecked
    if (shouldRunCase(case_filter, "toBeChecked: unchecked")) {
        page.setContent("<input type=checkbox></input>") catch {};
        const loc: Locator = page.locator("input");
        const checked = loc.isChecked() catch true;
        checkCase(&passed, &failed, "toBeChecked: unchecked", checked == false);
    }

    // 3. toBeChecked: with value
    if (shouldRunCase(case_filter, "toBeChecked: with value")) {
        page.setContent("<input type=checkbox checked=\"yes\"></input>") catch {};
        const loc: Locator = page.locator("input");
        const checked = loc.isChecked() catch false;
        checkCase(&passed, &failed, "toBeChecked: with value", checked == true);
    }

    // 4. toBeChecked: with indeterminate
    if (shouldRunCase(case_filter, "toBeChecked: with indeterminate")) {
        page.setContent("<input type=checkbox></input>") catch {};
        const loc: Locator = page.locator("input");
        * = loc.evaluate(alloc, "e => e.indeterminate = true") catch "";
        const indet = loc.evaluate(alloc, "e => e.indeterminate") catch "";
        checkCase(&passed, &failed, "toBeChecked: with indeterminate", std.mem.eql(u8, indet, "true"));
    }

    // 5. toBeChecked: with role
    if (shouldRunCase(case_filter, "toBeChecked: with role")) {
        page.setContent("<div role=checkbox aria-checked=true>I am checked</div>") catch {};
        const loc: Locator = page.locator("div");
        const checked = loc.isChecked() catch false;
        checkCase(&passed, &failed, "toBeChecked: with role", checked == true);
    }

    // 6. toBeEditable: default
    if (shouldRunCase(case_filter, "toBeEditable: default")) {
        page.setContent("<input></input>") catch {};
        const loc: Locator = page.locator("input");
        const editable = loc.isEditable() catch false;
        checkCase(&passed, &failed, "toBeEditable: default", editable == true);
    }

    // 7. toBeEditable: readonly
    if (shouldRunCase(case_filter, "toBeEditable: readonly")) {
        page.setContent("<input readonly></input>") catch {};
        const loc: Locator = page.locator("input");
        const editable = loc.isEditable() catch true;
        checkCase(&passed, &failed, "toBeEditable: readonly", editable == false);
    }

    // 8. toBeEnabled: default
    if (shouldRunCase(case_filter, "toBeEnabled: default")) {
        page.setContent("<button>Text</button>") catch {};
        const loc: Locator = page.locator("button");
        const enabled = loc.isEnabled() catch false;
        checkCase(&passed, &failed, "toBeEnabled: default", enabled == true);
    }

    // 9. toBeDisabled: default
    if (shouldRunCase(case_filter, "toBeDisabled: default")) {
        page.setContent("<button disabled>Text</button>") catch {};
        const loc: Locator = page.locator("button");
        const disabled = loc.isDisabled() catch false;
        const enabled = loc.isEnabled() catch true;
        checkCase(&passed, &failed, "toBeDisabled: default", disabled == true && enabled == false);
    }

    // 10. toBeDisabled: with value
    if (shouldRunCase(case_filter, "toBeDisabled: with value")) {
        page.setContent("<button disabled=\"yes\">Text</button>") catch {};
        const loc: Locator = page.locator("button");
        const disabled = loc.isDisabled() catch false;
        checkCase(&passed, &failed, "toBeDisabled: with value", disabled == true);
    }

    // 11. not.toBeDisabled: div
    if (shouldRunCase(case_filter, "not.toBeDisabled: div")) {
        page.setContent("<div disabled=\"yes\"></div>") catch {};
        const loc: Locator = page.locator("div");
        const disabled = loc.isDisabled() catch true;
        checkCase(&passed, &failed, "not.toBeDisabled: div", disabled == false);
    }

    // 12. toBeEmpty: input
    if (shouldRunCase(case_filter, "toBeEmpty: input")) {
        page.setContent("<input></input>") catch {};
        const loc: Locator = page.locator("input");
        const val = loc.inputValue(alloc) catch "err";
        checkCase(&passed, &failed, "toBeEmpty: input", val.len == 0);
    }

    // 13. not.toBeEmpty: input
    if (shouldRunCase(case_filter, "not.toBeEmpty: input")) {
        page.setContent("<input value=text></input>") catch {};
        const loc: Locator = page.locator("input");
        const val = loc.inputValue(alloc) catch "";
        checkCase(&passed, &failed, "not.toBeEmpty: input", std.mem.eql(u8, val, "text"));
    }

    // 14. toBeEmpty: div
    if (shouldRunCase(case_filter, "toBeEmpty: div")) {
        page.setContent("<div style=\"width: 50; height: 50px\"></div>") catch {};
        const loc: Locator = page.locator("div");
        const txt = loc.textContent(alloc) catch "err";
        checkCase(&passed, &failed, "toBeEmpty: div", txt.len == 0);
    }

    // 15. toBeVisible: default
    if (shouldRunCase(case_filter, "toBeVisible: default")) {
        page.setContent("<input></input>") catch {};
        const loc: Locator = page.locator("input");
        const visible = loc.isVisible() catch false;
        checkCase(&passed, &failed, "toBeVisible: default", visible == true);
    }

    // 16. toBeVisible: display none
    if (shouldRunCase(case_filter, "toBeVisible: display none")) {
        page.setContent("<button style=\"display: none\">hello</button>") catch {};
        const loc: Locator = page.locator("button");
        const visible = loc.isVisible() catch true;
        const hidden = loc.isHidden() catch false;
        checkCase(&passed, &failed, "toBeVisible: display none", visible == false && hidden == true);
    }

    // 17. toBeHidden: with value
    if (shouldRunCase(case_filter, "toBeHidden: with value")) {
        page.setContent("<input type=checkbox hidden=\"of course\"></input>") catch {};
        const loc: Locator = page.locator("input");
        const hidden = loc.isHidden() catch false;
        checkCase(&passed, &failed, "toBeHidden: with value", hidden == true);
    }

    // 18. toBeHidden: when nothing matches
    if (shouldRunCase(case_filter, "toBeHidden: when nothing matches")) {
        page.setContent("<div></div>") catch {};
        const loc: Locator = page.locator("button");
        const hidden = loc.isHidden() catch false;
        checkCase(&passed, &failed, "toBeHidden: when nothing matches", hidden == true);
    }

    // 19. toBeFocused: input
    if (shouldRunCase(case_filter, "toBeFocused: input")) {
        page.setContent("<input></input>") catch {};
        const loc: Locator = page.locator("input");
        const active = loc.evaluate(alloc, "e => { e.focus(); return document.activeElement.tagName; }") catch "";
        checkCase(&passed, &failed, "toBeFocused: input", std.mem.indexOf(u8, active, "INPUT") != null);
    }

    // 20. toBeAttached: default & hidden & not
    if (shouldRunCase(case_filter, "toBeAttached: default")) {
        page.setContent("<input></input><button style=\"display:none\">hello</button>") catch {};
        const c1 = page.locator("input").count() catch 0;
        const c2 = page.locator("button").count() catch 0;
        const c3 = page.locator("span").count() catch 99;
        checkCase(&passed, &failed, "toBeAttached: default", c1 == 1 && c2 == 1 && c3 == 0);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
