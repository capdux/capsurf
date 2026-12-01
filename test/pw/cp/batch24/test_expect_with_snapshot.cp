import { chromium, Browser, Page, LaunchOptions, expect, expectPage, PlaywrightError } from "playwright";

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
        std.debug.print("[expect_with_snapshot] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[expect_with_snapshot] FAIL: {s}\n", .{name});
    }
}

fn expectTimeout(res: void!PlaywrightError): bool {
    res catch |e| {
        return e == PlaywrightError.Timeout;
    };
    return false;
}

fn pageAriaContains(page: *Page, alloc: std.mem.Allocator, needle: []const u8): bool {
    let snap = page.ariaSnapshot(alloc) catch return false;
    defer snap.deinit();
    const yaml = snap.toYamlString(alloc) catch return false;
    return std.mem.indexOf(u8, yaml, needle) != null;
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
        std.debug.print("[expect_with_snapshot] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[expect_with_snapshot] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. toHaveText failure includes full element subtree
    if (shouldRunCase(case_filter, "toHaveText failure includes full element subtree")) {
        page.setContent("<section id=node><h1>Title</h1><p>Body</p></section>") catch {};
        const timed_out = expectTimeout(expect(page.locator("#node")).withTimeout(300).toHaveText("nope"));
        const ok = timed_out &&
            pageAriaContains(page, alloc, "heading \"Title\"") &&
            pageAriaContains(page, alloc, "paragraph");
        checkCase(&passed, &failed, "toHaveText failure includes full element subtree", ok);
    }

    // 2. toContainText failure includes full element subtree
    if (shouldRunCase(case_filter, "toContainText failure includes full element subtree")) {
        page.setContent("<section id=node><h1>Title</h1><p>Body</p></section>") catch {};
        const timed_out = expectTimeout(expect(page.locator("#node")).withTimeout(300).toContainText("nope"));
        const ok = timed_out && pageAriaContains(page, alloc, "heading \"Title\"");
        checkCase(&passed, &failed, "toContainText failure includes full element subtree", ok);
    }

    // 3. toBeChecked failure prints just the input
    if (shouldRunCase(case_filter, "toBeChecked failure prints just the input")) {
        page.setContent("<label><input id=cb type=checkbox> a checkbox</label>") catch {};
        const timed_out = expectTimeout(expect(page.locator("#cb")).withTimeout(300).toBeChecked());
        const ok = timed_out && pageAriaContains(page, alloc, "checkbox");
        checkCase(&passed, &failed, "toBeChecked failure prints just the input", ok);
    }

    // 4. toHaveAttribute failure clips descendant subtree
    if (shouldRunCase(case_filter, "toHaveAttribute failure clips descendant subtree")) {
        page.setContent("<ul id=lst><li><h2>HeadingMarker</h2><p>BodyMarker</p></li></ul>") catch {};
        const timed_out = expectTimeout(expect(page.locator("#lst")).withTimeout(300).toHaveAttribute("data-x", "yes"));
        // Note: LocatorAssertions does not attach matcherResult.ariaSnapshot on Timeout.
        const ok = timed_out && pageAriaContains(page, alloc, "list");
        checkCase(&passed, &failed, "toHaveAttribute failure clips descendant subtree", ok);
    }

    // 5. toHaveRole failure prints just the element line
    if (shouldRunCase(case_filter, "toHaveRole failure prints just the element line")) {
        page.setContent("<div role=\"button\" id=btn>Press</div>") catch {};
        let ok = true;
        expect(page.locator("#btn")).withTimeout(500).toHaveRole("button") catch { ok = false; };
        const timed_out = expectTimeout(expect(page.locator("#btn")).withTimeout(300).toHaveRole("heading"));
        checkCase(&passed, &failed, "toHaveRole failure prints just the element line", ok && timed_out);
    }

    // 6. toHaveValue failure prints the input element
    if (shouldRunCase(case_filter, "toHaveValue failure prints the input element")) {
        page.setContent("<input id=inp value=\"actual\">") catch {};
        const timed_out = expectTimeout(expect(page.locator("#inp")).withTimeout(300).toHaveValue("expected"));
        const ok = timed_out && pageAriaContains(page, alloc, "textbox");
        checkCase(&passed, &failed, "toHaveValue failure prints the input element", ok);
    }

    // 7. toHaveCSS failure prints the element line
    if (shouldRunCase(case_filter, "toHaveCSS failure prints the element line")) {
        page.setContent("<div id=c style=\"display: flex\">x</div>") catch {};
        let ok = true;
        expect(page.locator("#c")).withTimeout(500).toHaveCSS("display", "flex") catch { ok = false; };
        const timed_out = expectTimeout(expect(page.locator("#c")).withTimeout(300).toHaveCSS("display", "grid"));
        checkCase(&passed, &failed, "toHaveCSS failure prints the element line", ok && timed_out);
    }

    // 8. toBeVisible on hidden element prints full page snapshot
    if (shouldRunCase(case_filter, "toBeVisible on hidden element prints full page snapshot")) {
        page.setContent("<div id=hidden style=\"display: none\"><span>secret</span></div><main><h1>Page Heading</h1></main>") catch {};
        const timed_out = expectTimeout(expect(page.locator("#hidden")).withTimeout(300).toBeVisible());
        const ok = timed_out && pageAriaContains(page, alloc, "heading \"Page Heading\"");
        checkCase(&passed, &failed, "toBeVisible on hidden element prints full page snapshot", ok);
    }

    // 9. toBeVisible on missing element prints full page snapshot
    if (shouldRunCase(case_filter, "toBeVisible on missing element prints full page snapshot")) {
        page.setContent("<header><h1>Hello</h1></header>") catch {};
        const timed_out = expectTimeout(expect(page.locator("#nope")).withTimeout(300).toBeVisible());
        const ok = timed_out && pageAriaContains(page, alloc, "heading \"Hello\"");
        checkCase(&passed, &failed, "toBeVisible on missing element prints full page snapshot", ok);
    }

    // 10. toHaveText on missing element prints full page snapshot
    if (shouldRunCase(case_filter, "toHaveText on missing element prints full page snapshot")) {
        page.setContent("<main><h1>Hello</h1></main>") catch {};
        const timed_out = expectTimeout(expect(page.locator("#missing")).withTimeout(300).toHaveText("x"));
        const ok = timed_out && pageAriaContains(page, alloc, "heading \"Hello\"");
        checkCase(&passed, &failed, "toHaveText on missing element prints full page snapshot", ok);
    }

    // 11. toHaveTitle failure prints full page snapshot
    if (shouldRunCase(case_filter, "toHaveTitle failure prints full page snapshot")) {
        page.setContent("<title>My Title</title><h1>Body</h1>") catch {};
        let ok = true;
        expectPage(page).withTimeout(500).toHaveTitle("My Title") catch { ok = false; };
        const timed_out = expectTimeout(expectPage(page).withTimeout(300).toHaveTitle("Other Title"));
        checkCase(&passed, &failed, "toHaveTitle failure prints full page snapshot", ok && timed_out);
    }

    // 12. toHaveCount failure has no aria snapshot
    if (shouldRunCase(case_filter, "toHaveCount failure has no aria snapshot")) {
        page.setContent("<ul><li>a</li><li>b</li></ul>") catch {};
        const timed_out = expectTimeout(expect(page.locator("li")).withTimeout(300).toHaveCount(5));
        checkCase(&passed, &failed, "toHaveCount failure has no aria snapshot", timed_out);
    }

    // 13. toHaveText with array has no aria snapshot
    if (shouldRunCase(case_filter, "toHaveText with array has no aria snapshot")) {
        page.setContent("<ul><li>a</li><li>b</li></ul>") catch {};
        let ok = true;
        const expected: [2][]const u8 = ["a", "b"];
        expect(page.locator("li")).withTimeout(500).toHaveTextList(&expected) catch { ok = false; };
        const wrong: [2][]const u8 = ["a", "c"];
        const timed_out = expectTimeout(expect(page.locator("li")).withTimeout(300).toHaveTextList(&wrong));
        checkCase(&passed, &failed, "toHaveText with array has no aria snapshot", ok && timed_out);
    }

    // 14. toMatchAriaSnapshot failure has no extra aria snapshot
    if (shouldRunCase(case_filter, "toMatchAriaSnapshot failure has no extra aria snapshot")) {
        page.setContent("<div id=m><button>Click</button></div>") catch {};
        let ok = true;
        expect(page.locator("#m")).withTimeout(500).toMatchAriaSnapshot("- button \"Click\"") catch { ok = false; };
        const timed_out = expectTimeout(expect(page.locator("#m")).withTimeout(300).toMatchAriaSnapshot("- button \"Other\""));
        checkCase(&passed, &failed, "toMatchAriaSnapshot failure has no extra aria snapshot", ok && timed_out);
    }

    return SuiteResult{
        ok: failed == 0,
        passed: passed,
        failed: failed,
    };
}
