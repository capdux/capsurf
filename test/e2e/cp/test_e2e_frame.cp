import { chromium, Browser, Page, LaunchOptions } from "playwright";
import { evalTrue, checkCase } from "./e2e_helpers";

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[e2e_frame] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();
    defer browser.close();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[e2e_frame] newPage error: {any}\n", .{e});
        return false;
    };

    // Case 1: iframe srcdoc set after insertion
    let ok1: bool = false;
    let s1 = true;
    page.setContent("<body></body>") catch {
        s1 = false;
    };
    if (s1) {
        const expr1 =
            "(() => new Promise((resolve) => {" ++
            "  const f = document.createElement('iframe');" ++
            "  document.body.appendChild(f);" ++
            "  const timer = setTimeout(() => resolve(false), 6000);" ++
            "  f.onload = () => { clearTimeout(timer); resolve(f.contentDocument && f.contentDocument.getElementById('doc') ? f.contentDocument.getElementById('doc').textContent === 'from srcdoc' : false); };" ++
            "  f.srcdoc = '<p id=\"doc\">from srcdoc</p>';" ++
            "}))()";
        ok1 = evalTrue(page, expr1);
    }
    checkCase("e2e_frame", *passed, *failed, "iframe-srcdoc-after-insertion", ok1);

    // Case 2: iframe srcdoc set before insertion
    let ok2: bool = false;
    let s2 = true;
    page.setContent("<body></body>") catch {
        s2 = false;
    };
    if (s2) {
        const expr2 =
            "(() => new Promise((resolve) => {" ++
            "  const f = document.createElement('iframe');" ++
            "  f.srcdoc = '<p id=\"doc\">before insertion</p>';" ++
            "  const timer = setTimeout(() => resolve(false), 6000);" ++
            "  f.onload = () => { clearTimeout(timer); resolve(f.contentDocument && f.contentDocument.getElementById('doc') ? f.contentDocument.getElementById('doc').textContent === 'before insertion' : false); };" ++
            "  document.body.appendChild(f);" ++
            "}))()";
        ok2 = evalTrue(page, expr2);
    }
    checkCase("e2e_frame", *passed, *failed, "iframe-srcdoc-before-insertion", ok2);

    // Case 3: srcdoc takes precedence over src
    let ok3: bool = false;
    let s3 = true;
    page.setContent("<body></body>") catch {
        s3 = false;
    };
    if (s3) {
        const expr3 =
            "(() => new Promise((resolve) => {" ++
            "  const f = document.createElement('iframe');" ++
            "  f.src = 'data:text/html,<p id=\"doc\">from src</p>';" ++
            "  f.srcdoc = '<p id=\"doc\">srcdoc wins</p>';" ++
            "  const timer = setTimeout(() => resolve(false), 6000);" ++
            "  f.onload = () => { clearTimeout(timer); resolve(f.contentDocument && f.contentDocument.getElementById('doc') ? f.contentDocument.getElementById('doc').textContent === 'srcdoc wins' : false); };" ++
            "  document.body.appendChild(f);" ++
            "}))()";
        ok3 = evalTrue(page, expr3);
    }
    checkCase("e2e_frame", *passed, *failed, "iframe-srcdoc-precedence-over-src", ok3);

    // Case 4: sandboxed iframe blocks parent access
    let ok4: bool = false;
    let s4 = true;
    page.setContent("<body></body>") catch {
        s4 = false;
    };
    if (s4) {
        const expr4 =
            "(() => new Promise((resolve) => {" ++
            "  const f = document.createElement('iframe');" ++
            "  f.setAttribute('sandbox', '');" ++
            "  f.srcdoc = '<p>sandboxed</p>';" ++
            "  const timer = setTimeout(() => resolve(false), 6000);" ++
            "  f.onload = () => { clearTimeout(timer); resolve(f.contentDocument === null); };" ++
            "  document.body.appendChild(f);" ++
            "}))()";
        ok4 = evalTrue(page, expr4);
    }
    checkCase("e2e_frame", *passed, *failed, "iframe-sandbox-opaque-origin", ok4);

    std.debug.print("[e2e_frame] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
