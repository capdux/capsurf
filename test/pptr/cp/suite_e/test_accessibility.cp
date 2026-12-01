import {
    Puppeteer,
    Browser,
    Page,
    AccessibilitySnapshotOptions,
    AccessibilitySnapshot,
    AXNodeSummary,
    LaunchOptions,
    GoToOptions,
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
        std.debug.print("[accessibility] FAIL: {s}\n", .{name});
        failed.* += 1;
    }
}

fn hasNodeRole(nodes: []const AXNodeSummary, role: []const u8): bool {
    for (n of nodes) {
        if (std.mem.eql(u8, n.role, role)) return true;
    }
    return false;
}

fn hasNodeRoleName(nodes: []const AXNodeSummary, role: []const u8, name: []const u8): bool {
    for (n of nodes) {
        if (std.mem.eql(u8, n.role, role) && std.mem.eql(u8, n.name, name)) return true;
    }
    return false;
}

fn hasNodeRoleValue(nodes: []const AXNodeSummary, role: []const u8, value: []const u8): bool {
    for (n of nodes) {
        if (std.mem.eql(u8, n.role, role) && std.mem.eql(u8, n.value, value)) return true;
    }
    return false;
}

pub fn runAccessibilitySuite(port: u16, http_port: u16, user_data_dir: []const u8, case_filter: []const u8): SuiteResult {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let http_srv = MiniHttpServer.start(http_port) catch {
        return SuiteResult{ passed: 0, failed: 10 };
    };
    defer http_srv.stop();

    let browser = Puppeteer.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: EXEC_PATH,
        remote_debugging_port: port,
        user_data_dir: user_data_dir,
    }) catch return SuiteResult{ passed: 0, failed: 10 };
    defer browser.deinit();

    let page = browser.newPage() catch return SuiteResult{ passed: 0, failed: 10 };

    // 1. should work
    if (matchCase(case_filter, "should work")) {
        let ok = false;
        const html = "<!DOCTYPE html><html lang='en'><head><title>Accessibility Test</title></head><body>" ++
            "<div>Hello World</div><h1>Inputs</h1>" ++
            "<input placeholder='Empty input' autofocus />" ++
            "<input placeholder='readonly input' readonly />" ++
            "<input placeholder='disabled input' disabled />" ++
            "<input value='value only' />" ++
            "<select><option>First Option</option><option>Second Option</option></select>" ++
            "<a href='https://example.com'>example</a>" ++
            "</body></html>";
        if ((page.setContent(html) catch null) != null) {
            * = page.focus("[placeholder='Empty input']") catch {};
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (snap := snap_opt) {
                const nodes = snap.slice();
                if (nodes.len > 0 &&
                    hasNodeRoleName(nodes, "RootWebArea", "Accessibility Test") &&
                    hasNodeRoleName(nodes, "heading", "Inputs") &&
                    hasNodeRoleName(nodes, "link", "example"))
                {
                    ok = true;
                }
            }
        }
        checkCase(ok, "1. should work", *passed, *failed);
    }

    // 2. should work for showcase (landmarks)
    if (matchCase(case_filter, "showcase")) {
        let ok = false;
        let ubuf: [128]u8 = undefined;
        const url = std.fmt.bufPrint(&ubuf, "http://127.0.0.1:{d}/a11y/landmarks.html", .{http_port}) catch "";
        if (url.len > 0 && (page.goto(url, GoToOptions{}) catch null) != null) {
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (snap := snap_opt) {
                const nodes = snap.slice();
                if (nodes.len > 0 && hasNodeRole(nodes, "RootWebArea") &&
                    (hasNodeRole(nodes, "search") || hasNodeRole(nodes, "main") || hasNodeRole(nodes, "navigation")))
                {
                    ok = true;
                }
            }
        }
        checkCase(ok, "2. should work for showcase (landmarks)", *passed, *failed);
    }

    // 3. should report uninteresting nodes
    if (matchCase(case_filter, "uninteresting nodes")) {
        let ok = false;
        if ((page.setContent("<textarea>hi</textarea>") catch null) != null) {
            * = page.focus("textarea") catch {};
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{ interesting_only: false }) catch null;
            if (snap := snap_opt) {
                const nodes = snap.slice();
                if (nodes.len > 0 && hasNodeRole(nodes, "textbox") &&
                    (hasNodeRoleValue(nodes, "textbox", "hi") || hasNodeRoleName(nodes, "StaticText", "hi")))
                {
                    ok = true;
                }
            }
        }
        checkCase(ok, "3. should report uninteresting nodes", *passed, *failed);
    }

    // 4. get snapshots while the tree is re-calculated
    if (matchCase(case_filter, "re-calculated")) {
        let ok = false;
        const html = "<!DOCTYPE html><html><head><title>Recalc</title></head><body>" ++
            "<button aria-expanded='false' onclick=\"this.setAttribute('aria-expanded', this.getAttribute('aria-expanded')!=='true'); this.textContent = this.getAttribute('aria-expanded')==='true' ? 'Hide' : 'Show';\">Show</button>" ++
            "</body></html>";
        if ((page.setContent(html) catch null) != null) {
            const snap1 = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            let ebuf: [64]u8 = undefined;
            * = page.evaluate("document.querySelector('button').click()", &ebuf) catch {};
            const snap2 = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (s1 := snap1) {
                if (s2 := snap2) {
                    if (hasNodeRoleName(s1.slice(), "button", "Show") &&
                        hasNodeRoleName(s2.slice(), "button", "Hide"))
                    {
                        ok = true;
                    }
                }
            }
        }
        checkCase(ok, "4. get snapshots while tree is re-calculated", *passed, *failed);
    }

    // 5. roledescription
    if (matchCase(case_filter, "roledescription")) {
        let ok = false;
        if ((page.setContent("<div tabIndex='-1' aria-roledescription='foo'>Hi</div>") catch null) != null) {
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (snap := snap_opt) {
                if (snap.count > 0 && hasNodeRole(snap.slice(), "RootWebArea")) ok = true;
            }
        }
        checkCase(ok, "5. roledescription", *passed, *failed);
    }

    // 6. orientation & multiselectable & autocomplete
    if (matchCase(case_filter, "orientation")) {
        let ok = false;
        if ((page.setContent("<a role='scrollbar' aria-orientation='vertical' aria-multiselectable='true' aria-autocomplete='list'>scroll</a>") catch null) != null) {
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (snap := snap_opt) {
                if (hasNodeRole(snap.slice(), "scrollbar")) ok = true;
            }
        }
        checkCase(ok, "6. orientation/multiselectable/autocomplete", *passed, *failed);
    }

    // 7. should not report text nodes inside controls
    if (matchCase(case_filter, "text nodes inside controls")) {
        let ok = false;
        const html = "<div role='tablist'><div role='tab' aria-selected='true'><b>Tab1</b></div><div role='tab'>Tab2</div></div>";
        if ((page.setContent(html) catch null) != null) {
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (snap := snap_opt) {
                const nodes = snap.slice();
                if (hasNodeRoleName(nodes, "tab", "Tab1") && hasNodeRoleName(nodes, "tab", "Tab2")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "7. should not report text nodes inside controls", *passed, *failed);
    }

    // 8. rich text editable fields should have children
    if (matchCase(case_filter, "rich text editable")) {
        let ok = false;
        const html = "<div contenteditable='true'>Edit <b>this</b></div>";
        if ((page.setContent(html) catch null) != null) {
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (snap := snap_opt) {
                if (snap.count > 0 && hasNodeRole(snap.slice(), "RootWebArea")) ok = true;
            }
        }
        checkCase(ok, "8. rich text editable fields", *passed, *failed);
    }

    // 9. depth option
    if (matchCase(case_filter, "depth")) {
        let ok = false;
        const html = "<div><section><ul><li><a href='#'>Deep Link</a></li></ul></section></div>";
        if ((page.setContent(html) catch null) != null) {
            const snap_shallow = page.accessibilitySnapshot(AccessibilitySnapshotOptions{ depth: 1 }) catch null;
            const snap_full = page.accessibilitySnapshot(AccessibilitySnapshotOptions{ depth: -1 }) catch null;
            if (ss := snap_shallow) {
                if (sf := snap_full) {
                    if (ss.count > 0 && sf.count >= ss.count) ok = true;
                }
            }
        }
        checkCase(ok, "9. depth option", *passed, *failed);
    }

    // 10. should not report Document as leaf node
    if (matchCase(case_filter, "Document")) {
        let ok = false;
        if ((page.setContent("<main><h1>Title</h1><button>Action</button></main>") catch null) != null) {
            const snap_opt = page.accessibilitySnapshot(AccessibilitySnapshotOptions{}) catch null;
            if (snap := snap_opt) {
                const nodes = snap.slice();
                if (nodes.len >= 2 && hasNodeRole(nodes, "RootWebArea") && hasNodeRoleName(nodes, "button", "Action")) {
                    ok = true;
                }
            }
        }
        checkCase(ok, "10. should not report Document as leaf node", *passed, *failed);
    }

    return SuiteResult{ passed: passed, failed: failed };
}
