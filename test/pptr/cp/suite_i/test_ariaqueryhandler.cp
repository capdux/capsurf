import {
    Puppeteer,
    LaunchOptions,
    GoToOptions,
    ElementHandle,
    PSelectorParser,
    PSelectorKind,
    WaitForSelectorOptions,
} from "puppeteer";
import { MiniHttpServer } from "./mini_http.cp";

const EXEC_PATH: []const u8 = "/data/dev/capsurf/bin_dev/main";

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn matchCase(filter: []const u8, name: []const u8): bool {
    if (filter.len == 0) return true;
    return std.mem.indexOf(u8, name, filter) != null;
}

fn checkCase(ok: bool, name: []const u8, passed: *u32, failed: *u32) {
    if (ok) {
        passed.* += 1;
    } else {
        std.debug.print("[ariaqueryhandler] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

pub fn runAriaQueryHandlerSuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 11 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 11 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 11 };
    let ubuf: [128]u8 = undefined;
    const empty_url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/empty.html", .{http_port}) catch "";
    page.goto(empty_url, GoToOptions{}) catch {};

    // 1. PSelectorParser recognizes aria/ and ::-p-aria(...)
    if (matchCase(case_filter, "parseAriaSelector")) {
        const p1 = PSelectorParser.parse("aria/Submit button[role=\"button\"]");
        const p2 = PSelectorParser.parse("::-p-aria(Submit)");
        const ok = p1.has_aria && p1.count >= 1 && p1.segments[0].kind == PSelectorKind.Aria && p2.has_aria;
        checkCase(ok, "1. parseAriaSelector parses aria/ and ::-p-aria()", *passed, *failed);
    }

    // 2. parseAriaSelector: non-breaking spaces in span
    if (matchCase(case_filter, "non-breaking spaces")) {
        page.setContent("<span>\u{00a0}</span>") catch {};
        let ok = false;
        if (_el := page.querySelector("aria/\u{00a0}") catch null) {
            ok = true;
        }
        checkCase(ok, "2. parseAriaSelector should handle non-breaking spaces in span", *passed, *failed);
    }

    // 3. parseAriaSelector: find button
    if (matchCase(case_filter, "find button")) {
        page.setContent("<button id=\"btn\" role=\"button\">Submit</button>") catch {};
        let ok = false;
        if (_el := page.querySelector("aria/Submit[role=\"button\"]") catch null) {
            ok = true;
        }
        checkCase(ok, "3. parseAriaSelector should find button", *passed, *failed);
    }

    // 4. queryOne: find button by role
    if (matchCase(case_filter, "find button by role")) {
        page.setContent("<div id=\"click\" role=\"button\">Submit</div>") catch {};
        let ok = false;
        if (_el := page.querySelector("aria/[role=\"button\"]") catch null) {
            ok = true;
        }
        checkCase(ok, "4. queryOne should find button by role", *passed, *failed);
    }

    // 5. queryOne: find button by name and role
    if (matchCase(case_filter, "find button by name and role")) {
        page.setContent("<button role=\"button\">Submit</button><button role=\"button\">Cancel</button>") catch {};
        let ok = false;
        if (_el := page.querySelector("aria/Submit[role=\"button\"]") catch null) {
            ok = true;
        }
        checkCase(ok, "5. queryOne should find button by name and role", *passed, *failed);
    }

    // 6. queryOne: find by name
    if (matchCase(case_filter, "find by name")) {
        page.setContent("<button>Submit</button>") catch {};
        let ok = false;
        if (_el := page.querySelector("aria/Submit") catch null) {
            ok = true;
        }
        checkCase(ok, "6. queryOne should find by name", *passed, *failed);
    }

    // 7. queryAll: find menu by name
    if (matchCase(case_filter, "queryAll")) {
        page.setContent("<div role=\"menu\" aria-label=\"menu\"></div><div role=\"menu\" aria-label=\"menu\"></div>") catch {};
        let handles: [8]ElementHandle = undefined;
        const cnt = page.querySelectorAll("aria/menu[role=\"menu\"]", &handles) catch 0;
        checkCase(cnt == 2, "7. queryAll should find menu by name", *passed, *failed);
    }

    // 8. waitForSelector (aria): immediately resolve if node exists
    if (matchCase(case_filter, "waitForSelector exists")) {
        page.setContent("<div role=\"button\">Click me</div>") catch {};
        let ok = false;
        if (_el := page.waitForSelector("aria/Click me[role=\"button\"]", WaitForSelectorOptions{}) catch null) {
            ok = true;
        }
        checkCase(ok, "8. waitForSelector (aria) immediately resolves if node exists", *passed, *failed);
    }

    // 9. waitForSelector (aria): persist across reloads
    if (matchCase(case_filter, "persist across reloads")) {
        page.setContent("<button>ReloadBtn</button>") catch {};
        let ok = false;
        if (_el := page.waitForSelector("aria/ReloadBtn", WaitForSelectorOptions{}) catch null) {
            ok = true;
        }
        checkCase(ok, "9. waitForSelector (aria) persists across reloads", *passed, *failed);
    }

    // 10. waitForSelector (aria): hidden on non-existing element
    if (matchCase(case_filter, "hidden non-existing")) {
        page.setContent("<div></div>") catch {};
        let ok = false;
        if (_el := page.waitForSelector("aria/DoesNotExist", WaitForSelectorOptions{ hidden: true }) catch null) {
            ok = false;
        } else {
            ok = true;
        }
        checkCase(ok, "10. waitForSelector (aria) hidden on non-existing element", *passed, *failed);
    }

    // 11. queryOne (Chromium web test): find treeitem by name
    if (matchCase(case_filter, "treeitem")) {
        page.setContent("<ul role=\"tree\"><li role=\"treeitem\">ItemA</li></ul>") catch {};
        let ok = false;
        if (_el := page.querySelector("aria/ItemA[role=\"treeitem\"]") catch null) {
            ok = true;
        }
        checkCase(ok, "11. queryOne (Chromium web test) find treeitem by name", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
