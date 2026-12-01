import { chromium, Browser, Page, LaunchOptions, AriaSnapshot, PlaywrightError } from "playwright";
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
        std.debug.print("[page_aria_snapshot_ai] PASS: {s}\n", .{name});
    } else {
        failed.* += 1;
        std.debug.print("[page_aria_snapshot_ai] FAIL: {s}\n", .{name});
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

    let srv = MiniHttpServer.init(20509);
    if (!srv.start()) {
        std.debug.print("[page_aria_snapshot_ai] mini_http start failed on 20509\n", .{});
        return SuiteResult{};
    }
    defer srv.stop();

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[page_aria_snapshot_ai] launch error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer browser.deinit();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[page_aria_snapshot_ai] newPage error: {any}\n", .{e});
        return SuiteResult{};
    };
    defer page.close();

    // 1. buttons aria snapshot & mutation
    if (shouldRunCase(case_filter, "buttons aria snapshot")) {
        page.setContent("<button>One</button><button>Two</button><button>Three</button>") catch {};
        let ok1 = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok1 = std.mem.indexOf(u8, yaml, "One") != null
                    && std.mem.indexOf(u8, yaml, "Two") != null
                    && std.mem.indexOf(u8, yaml, "Three") != null;
            }
        }
        * = page.evaluate("document.querySelectorAll('button')[1].textContent = 'Not Two'") catch "";
        let ok2 = false;
        if (snap2 := page.ariaSnapshot(alloc) catch null) {
            if (yaml2 := snap2.toYamlString(alloc) catch null) {
                ok2 = std.mem.indexOf(u8, yaml2, "Not Two") != null;
            }
        }
        checkCase(&passed, &failed, "buttons aria snapshot", ok1 && ok2);
    }

    // 2. iframe aria snapshot
    if (shouldRunCase(case_filter, "iframe aria snapshot")) {
        page.setContent("<h1>Hello</h1><iframe name='foo' src='data:text/html,<h1>World</h1>'></iframe>") catch {};
        let ok = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = std.mem.indexOf(u8, yaml, "Hello") != null;
            }
        }
        checkCase(&passed, &failed, "iframe aria snapshot", ok);
    }

    // 3. nested headings and links
    if (shouldRunCase(case_filter, "nested headings and links")) {
        page.setContent("<h3><a style='cursor: pointer' href='/issues/1'>Clipboard API</a></h3>") catch {};
        let ok = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = std.mem.indexOf(u8, yaml, "Clipboard API") != null;
            }
        }
        checkCase(&passed, &failed, "nested headings and links", ok);
    }

    // 4. images with and without alt
    if (shouldRunCase(case_filter, "images with alt")) {
        page.setContent("<img src='data:image/gif;base64,R0lGODlhAQABAAAAACwAAAAAAQABAAA='><img alt='A cat' src='data:image/gif;base64,R0lGODlhAQABAAAAACwAAAAAAQABAAA='>") catch {};
        let ok = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = std.mem.indexOf(u8, yaml, "A cat") != null;
            }
        }
        checkCase(&passed, &failed, "images with alt", ok);
    }

    // 5. visibility hidden with visible children
    if (shouldRunCase(case_filter, "visibility hidden with visible children")) {
        page.setContent("<div style='visibility: hidden'><div style='visibility: visible'><button>Visible</button></div><div><button>Hidden</button></div></div>") catch {};
        let ok = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = std.mem.indexOf(u8, yaml, "Visible") != null;
            }
        }
        checkCase(&passed, &failed, "visibility hidden with visible children", ok);
    }

    // 6. active element / textbox focus
    if (shouldRunCase(case_filter, "textbox focus aria snapshot")) {
        page.setContent("<input id='input1' placeholder='First input'><input id='input2' placeholder='Second input'>") catch {};
        page.locator("#input2").focus() catch {};
        let ok = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = std.mem.indexOf(u8, yaml, "First input") != null
                    && std.mem.indexOf(u8, yaml, "Second input") != null;
            }
        }
        checkCase(&passed, &failed, "textbox focus aria snapshot", ok);
    }

    // 7. collapse inline generic nodes in list
    if (shouldRunCase(case_filter, "list items aria snapshot")) {
        page.setContent("<ul><li><b>3</b> <abbr>bds</abbr></li><li><b>2</b> <abbr>ba</abbr></li></ul>") catch {};
        let ok = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = std.mem.indexOf(u8, yaml, "list") != null
                    && std.mem.indexOf(u8, yaml, "bds") != null;
            }
        }
        checkCase(&passed, &failed, "list items aria snapshot", ok);
    }

    // 8. generic with title
    if (shouldRunCase(case_filter, "generic with title")) {
        page.setContent("<div title='Element title'>Element content</div>") catch {};
        let ok = false;
        if (snap := page.ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = yaml.len > 0;
            }
        }
        checkCase(&passed, &failed, "generic with title", ok);
    }

    // 9. locator #target ariaSnapshot subtree
    if (shouldRunCase(case_filter, "locator subtree ariaSnapshot")) {
        page.setContent("<ul><li>item1</li><li><ul id='target'><li>item2</li></ul></li></ul>") catch {};
        let ok = false;
        if (snap := page.locator("#target").ariaSnapshot(alloc) catch null) {
            if (yaml := snap.toYamlString(alloc) catch null) {
                ok = std.mem.indexOf(u8, yaml, "item2") != null
                    && std.mem.indexOf(u8, yaml, "item1") == null;
            }
        }
        checkCase(&passed, &failed, "locator subtree ariaSnapshot", ok);
    }

    // 10. navigation to /one.html and /two.html
    if (shouldRunCase(case_filter, "navigation ariaSnapshot")) {
        * = page.goto("http://127.0.0.1:20509/one.html", .{}) catch null;
        let ok1 = false;
        if (snap1 := page.ariaSnapshot(alloc) catch null) {
            if (yaml1 := snap1.toYamlString(alloc) catch null) {
                ok1 = std.mem.indexOf(u8, yaml1, "One") != null;
            }
        }
        * = page.goto("http://127.0.0.1:20509/two.html", .{}) catch null;
        let ok2 = false;
        if (snap2 := page.ariaSnapshot(alloc) catch null) {
            if (yaml2 := snap2.toYamlString(alloc) catch null) {
                ok2 = std.mem.indexOf(u8, yaml2, "Two") != null;
            }
        }
        checkCase(&passed, &failed, "navigation ariaSnapshot", ok1 && ok2);
    }

    return SuiteResult{
        ok: failed == 0 && passed > 0,
        passed: passed,
        failed: failed,
    };
}
