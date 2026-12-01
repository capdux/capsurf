// Transpiled & adapted from Playwright test/pw/.playwright/tests/page/to-match-aria-snapshot.spec.ts
import { chromium, Browser, Page, LaunchOptions, AriaSnapshot } from "playwright";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkAriaContains(
    page: *Page,
    alloc: std.mem.Allocator,
    passed: *u32,
    failed: *u32,
    name: []const u8,
    expected_sub: []const u8,
    negate: bool,
) {
    let snap: AriaSnapshot = page.ariaSnapshot(alloc) catch |e| {
        std.debug.print("[to_match_aria_snapshot] FAIL: {s} (ariaSnapshot err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer snap.deinit();

    const raw_yaml = snap.toYamlString(alloc) catch |e| {
        std.debug.print("[to_match_aria_snapshot] FAIL: {s} (toYamlString err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer alloc.free(raw_yaml);

    const has = std.mem.indexOf(u8, raw_yaml, expected_sub) != null;
    const ok = if (negate) !has else has;
    if (ok) {
        passed.* += 1;
        std.debug.print("[to_match_aria_snapshot] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        const max_len: usize = 160;
        const preview = if (raw_yaml.len > max_len) raw_yaml[0..max_len] else raw_yaml;
        std.debug.print("[to_match_aria_snapshot] FAIL: {s} (got: {s})\n", .{ name, preview });
    }
}

fn checkAriaRegex(
    page: *Page,
    alloc: std.mem.Allocator,
    passed: *u32,
    failed: *u32,
    name: []const u8,
    re: *RegExp,
) {
    let snap: AriaSnapshot = page.ariaSnapshot(alloc) catch |e| {
        std.debug.print("[to_match_aria_snapshot] FAIL: {s} (ariaSnapshot err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer snap.deinit();

    const raw_yaml = snap.toYamlString(alloc) catch |e| {
        std.debug.print("[to_match_aria_snapshot] FAIL: {s} (toYamlString err={any})\n", .{ name, e });
        failed.* += 1;
        return;
    };
    defer alloc.free(raw_yaml);

    if (re.test(raw_yaml)) {
        passed.* += 1;
        std.debug.print("[to_match_aria_snapshot] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[to_match_aria_snapshot] FAIL: {s} (regex mismatch: {s})\n", .{ name, raw_yaml });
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
        std.debug.print("[to_match_aria_snapshot] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[to_match_aria_snapshot] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. should match page
    if (shouldRunCase(case_filter, "should match page")) {
        page.setContent("<h1>title</h1>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should match page", "- heading \"title\"", false);
    }

    // 2. should match page complex
    if (shouldRunCase(case_filter, "should match page complex")) {
        page.setContent("<h1>Microsoft</h1><div>Open source projects and samples from Microsoft</div><ul><li><a href=\"about:blank\">Playwright</a></li></ul>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should match page complex", "- heading \"Microsoft\"", false);
    }

    // 3. should match page with not
    if (shouldRunCase(case_filter, "should match page with not")) {
        page.setContent("<h1>title</h1>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should match page with not", "- heading \"wrong\"", true);
    }

    // 4. should match in list
    if (shouldRunCase(case_filter, "should match in list")) {
        page.setContent("<h1>title</h1><h1>title 2</h1>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should match in list", "- heading \"title\"", false);
    }

    // 5. should match list with accessible name
    if (shouldRunCase(case_filter, "should match list with accessible name")) {
        page.setContent("<ul aria-label=\"my list\"><li>one</li><li>two</li></ul>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should match list with accessible name", "- list \"my list\":", false);
    }

    // 6. should match deep item
    if (shouldRunCase(case_filter, "should match deep item")) {
        page.setContent("<div><h1>title</h1><h1>title 2</h1></div>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should match deep item", "- heading \"title\"", false);
    }

    // 7. should match complex
    if (shouldRunCase(case_filter, "should match complex")) {
        page.setContent("<ul><li><a href='about:blank'>link</a></li></ul>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should match complex", "- link \"link\"", false);
    }

    // 8. should match regex
    if (shouldRunCase(case_filter, "should match regex")) {
        page.setContent("<h1>Issues 12</h1>") catch {};
        checkAriaRegex(page, alloc, &passed, &failed, "should match regex", /heading "Issues \d+"/);
    }

    // 9. should allow text nodes
    if (shouldRunCase(case_filter, "should allow text nodes")) {
        page.setContent("<h1>Microsoft</h1><div>Open source projects and samples from Microsoft</div>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "should allow text nodes", "Open source projects and samples from Microsoft", false);
    }

    // 10. checked attribute
    if (shouldRunCase(case_filter, "checked attribute")) {
        page.setContent("<input type=checkbox checked>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "checked attribute", "[checked]", false);
    }

    // 11. disabled attribute
    if (shouldRunCase(case_filter, "disabled attribute")) {
        page.setContent("<button disabled>Click</button>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "disabled attribute", "[disabled]", false);
    }

    // 12. expanded attribute
    if (shouldRunCase(case_filter, "expanded attribute")) {
        page.setContent("<button aria-expanded=\"true\">Menu</button>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "expanded attribute", "[expanded]", false);
    }

    // 13. level attribute
    if (shouldRunCase(case_filter, "level attribute")) {
        page.setContent("<h3>Sub</h3>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "level attribute", "[level=3]", false);
    }

    // 14. pressed attribute
    if (shouldRunCase(case_filter, "pressed attribute")) {
        page.setContent("<button aria-pressed=\"true\">Toggle</button>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "pressed attribute", "[pressed]", false);
    }

    // 15. selected attribute
    if (shouldRunCase(case_filter, "selected attribute")) {
        page.setContent("<div role=\"option\" aria-selected=\"true\">Opt</div>") catch {};
        checkAriaContains(page, alloc, &passed, &failed, "selected attribute", "[selected]", false);
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
