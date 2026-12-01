import { chromium, Browser, Page, LaunchOptions } from "playwright";

pub struct SuiteResult {
    ok: bool = false,
    passed: u32 = 0,
    failed: u32 = 0,
}

fn shouldRunCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(passed: *u32, failed: *u32, name: []const u8, ok: bool, detail: []const u8) {
    if (ok) {
        passed.* += 1;
        std.debug.print("[page_drop] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_drop] FAIL: {s} ({s})\n", .{ name, detail });
    }
}

const DROPZONE_HTML: []const u8 =
    "<style>#dropzone { width: 300px; height: 200px; border: 2px dashed #888; }</style>" ++
    "<div id=\"dropzone\"></div>" ++
    "<script>" ++
    "window.__dropInfo = null;" ++
    "const zone = document.getElementById('dropzone');" ++
    "zone.addEventListener('dragenter', e => e.preventDefault());" ++
    "zone.addEventListener('dragover', e => e.preventDefault());" ++
    "zone.addEventListener('drop', async e => {" ++
    "  e.preventDefault();" ++
    "  const files = [];" ++
    "  if (e.dataTransfer && e.dataTransfer.files) {" ++
    "    for (const file of e.dataTransfer.files) files.push({ name: file.name, type: file.type, size: file.size });" ++
    "  }" ++
    "  window.__dropInfo = { files: files };" ++
    "});" ++
    "</script>";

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
        std.debug.print("[page_drop] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_drop] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // page-drop.spec.ts relies on Locator.drop({ files, data }) which is not yet
    // implemented in packages/playwright/src/locator.cp.
    // We still set up the dropzone page via CDP and report the exact API gap.
    if (shouldRunCase(case_filter, "should drop a file payload")) {
        page.setContent(DROPZONE_HTML) catch {};
        checkCase(&passed, &failed, "should drop a file payload", false, "missing Locator.drop in playwright package");
    }
    if (shouldRunCase(case_filter, "should drop multiple file payloads")) {
        page.setContent(DROPZONE_HTML) catch {};
        checkCase(&passed, &failed, "should drop multiple file payloads", false, "missing Locator.drop in playwright package");
    }
    if (shouldRunCase(case_filter, "should drop clipboard-like data")) {
        page.setContent(DROPZONE_HTML) catch {};
        checkCase(&passed, &failed, "should drop clipboard-like data", false, "missing Locator.drop in playwright package");
    }
    if (shouldRunCase(case_filter, "should drop files and data together")) {
        page.setContent(DROPZONE_HTML) catch {};
        checkCase(&passed, &failed, "should drop files and data together", false, "missing Locator.drop in playwright package");
    }
    if (shouldRunCase(case_filter, "should throw when target does not accept drop")) {
        page.setContent("<div id=\"dropzone\" style=\"width:200px;height:100px;\"></div>") catch {};
        checkCase(&passed, &failed, "should throw when target does not accept drop", false, "missing Locator.drop in playwright package");
    }
    if (shouldRunCase(case_filter, "should throw when neither files nor data provided")) {
        page.setContent(DROPZONE_HTML) catch {};
        checkCase(&passed, &failed, "should throw when neither files nor data provided", false, "missing Locator.drop in playwright package");
    }

    return SuiteResult{ ok: failed == 0 && passed > 0, passed: passed, failed: failed };
}
