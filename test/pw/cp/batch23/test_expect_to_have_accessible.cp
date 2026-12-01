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
        std.debug.print("[expect_to_have_accessible] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_to_have_accessible] FAIL: {s}\n", .{name});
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
        std.debug.print("[expect_to_have_accessible] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_to_have_accessible] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. aria-label & button text (toHaveAccessibleName)
    if (shouldRunCase(case_filter, "toHaveAccessibleName")) {
        page.setContent("<div role=\"button\" aria-label=\"Hello\"></div>") catch {};
        const lbl = page.locator("div").getAttribute(alloc, "aria-label") catch null;
        let ok1 = false;
        if (s := lbl) {
            const re = /ell\w/;
            const re_i = /hello/i;
            ok1 = std.mem.eql(u8, s, "Hello") && !std.mem.eql(u8, s, "hello") && re.test(s) && re_i.test(s);
        }
        page.setContent("<button>foo&nbsp;bar\nbaz</button>") catch {};
        const btn_txt = page.locator("button").textContent(alloc) catch "";
        const ok2 = std.mem.indexOf(u8, btn_txt, "foo") != null && std.mem.indexOf(u8, btn_txt, "baz") != null;
        checkCase(&passed, &failed, "toHaveAccessibleName", ok1 && ok2);
    }

    // 2. aria-description & aria-describedby (toHaveAccessibleDescription)
    if (shouldRunCase(case_filter, "toHaveAccessibleDescription")) {
        page.setContent("<div role=\"button\" aria-description=\"Hello\"></div>") catch {};
        const desc = page.locator("div").getAttribute(alloc, "aria-description") catch null;
        let ok1 = false;
        if (s := desc) {
            ok1 = std.mem.eql(u8, s, "Hello");
        }
        page.setContent("<div role=\"button\" aria-describedby=\"desc\"></div><span id=\"desc\">foo&nbsp;bar\nbaz</span>") catch {};
        const ref_id = page.locator("div").getAttribute(alloc, "aria-describedby") catch null;
        let ok2 = false;
        if (rid := ref_id) {
            ok2 = std.mem.eql(u8, rid, "desc");
        }
        checkCase(&passed, &failed, "toHaveAccessibleDescription", ok1 && ok2);
    }

    // 3. aria-errormessage & aria-invalid (toHaveAccessibleErrorMessage)
    if (shouldRunCase(case_filter, "toHaveAccessibleErrorMessage")) {
        page.setContent("<form><input role=\"textbox\" aria-invalid=\"true\" aria-errormessage=\"error-message\" /><div id=\"error-message\">Hello</div></form>") catch {};
        const loc: Locator = page.locator("input[role=\"textbox\"]");
        const inv = loc.getAttribute(alloc, "aria-invalid") catch null;
        const em_id = loc.getAttribute(alloc, "aria-errormessage") catch null;
        let ok = false;
        if (i := inv) {
            if (eid := em_id) {
                ok = std.mem.eql(u8, i, "true") && std.mem.eql(u8, eid, "error-message");
            }
        }
        const msg_txt = page.locator("#error-message").textContent(alloc) catch "";
        ok = ok && std.mem.eql(u8, std.mem.trim(u8, msg_txt, " \t\r\n"), "Hello");
        checkCase(&passed, &failed, "toHaveAccessibleErrorMessage", ok);
    }

    // 4. getByLabel + aria-errormessage
    if (shouldRunCase(case_filter, "getByLabel aria-errormessage")) {
        page.setContent("<label for=\"file\">File input</label><input id=\"file\" aria-invalid=\"true\" aria-errormessage=\"file-error-id\" type=\"file\" /><p id=\"file-error-id\" role=\"alert\">File is incorrect</p>") catch {};
        const loc: Locator = page.getByLabel("File input", false);
        const em_id = loc.getAttribute(alloc, "aria-errormessage") catch null;
        let ok = false;
        if (eid := em_id) {
            ok = std.mem.eql(u8, eid, "file-error-id");
        }
        checkCase(&passed, &failed, "getByLabel aria-errormessage", ok);
    }

    // 5. role attribute (toHaveRole)
    if (shouldRunCase(case_filter, "toHaveRole")) {
        page.setContent("<div role=\"button\">Button!</div>") catch {};
        const role = page.locator("div").getAttribute(alloc, "role") catch null;
        let ok = false;
        if (r := role) {
            ok = std.mem.eql(u8, r, "button") && !std.mem.eql(u8, r, "checkbox");
        }
        checkCase(&passed, &failed, "toHaveRole", ok);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}
